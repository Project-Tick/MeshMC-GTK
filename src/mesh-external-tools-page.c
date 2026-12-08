/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "mesh-dialogs.h"
#include "mesh-file-system.h"
#include "mesh-jprofiler.h"
#include "mesh-jvisualvm.h"
#include "mesh-mcedit-tool.h"
#include "mesh-settings-page.h"

typedef struct
{
  const gchar *setting, *group, *picker, *link, *problem, *success;
  gboolean folder;
  gboolean (*validate) (const gchar *, GError **);
} ToolSpec;

static const ToolSpec specs[] = {
  { "JProfilerPath", NC_ ("ExternalToolsPage|", "JProfiler"), NC_ ("ExternalToolsPage|", "JProfiler Folder"), "https://www.ej-technologies.com/products/jprofiler/overview.html",
    NC_ ("ExternalToolsPage|", "Error while checking JProfiler install:\n%1"), NC_ ("ExternalToolsPage|", "JProfiler setup seems to be OK"), TRUE, mesh_jprofiler_check },
  { "JVisualVMPath", NC_ ("ExternalToolsPage|", "JVisualVM"), NC_ ("ExternalToolsPage|", "JVisualVM Executable"), "https://visualvm.github.io/",
    NC_ ("ExternalToolsPage|", "Error while checking JVisualVM install:\n%1"), NC_ ("ExternalToolsPage|", "JVisualVM setup seems to be OK"), FALSE, mesh_jvisualvm_check },
  { "MCEditPath", NC_ ("ExternalToolsPage|", "MCEdit"),
#ifdef __APPLE__
    NC_ ("ExternalToolsPage|", "MCEdit Application"), "https://www.mcedit.net/", NC_ ("ExternalToolsPage|", "Error while checking MCEdit install:\n%1"), NC_ ("ExternalToolsPage|", "MCEdit setup seems to be OK"), FALSE,
#else
    NC_ ("ExternalToolsPage|", "MCEdit Folder"), "https://www.mcedit.net/", NC_ ("ExternalToolsPage|", "Error while checking MCEdit install:\n%1"), NC_ ("ExternalToolsPage|", "MCEdit setup seems to be OK"), TRUE,
#endif
    mesh_mcedit_check },
  { "JsonEditor", NC_ ("ExternalToolsPage|", "External Editors (leave empty for system default)"), NC_ ("ExternalToolsPage|", "JSON Editor"), NULL,
    NC_ ("ExternalToolsPage|", "The file chosen does not seem to be an executable"), NULL, FALSE, NULL },
};

typedef struct
{
  GtkWidget *page;
  GtkEditable *entry;
  const ToolSpec *spec;
} Tool;

static gboolean
check (Tool *tool, const gchar *path, gboolean inform_success)
{
  const ToolSpec *spec = tool->spec;
  g_autoptr (GError) error = NULL;
  gboolean ok = spec->validate ? spec->validate (path, &error) : g_file_test (path, G_FILE_TEST_IS_REGULAR) && g_file_test (path, G_FILE_TEST_IS_EXECUTABLE);
  if (!ok)
    {
      g_autofree gchar *detail = error ? mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, "ExternalToolsPage|", spec->problem), (const gchar *[]){ error->message, NULL })
                                       : NULL;
      mesh_custom_message_box_show (tool->page, (spec->validate ? C_ ("ExternalToolsPage|", "Error") : C_ ("ExternalToolsPage|", "Invalid")), detail ? detail : g_dpgettext2 (GETTEXT_PACKAGE, "ExternalToolsPage|", spec->problem));
    }
  else if (inform_success)
    mesh_custom_message_box_show (tool->page, C_ ("ExternalToolsPage|", "OK"), g_dpgettext2 (GETTEXT_PACKAGE, "ExternalToolsPage|", spec->success));
  return ok;
}

static void
check_clicked (GtkButton *button, Tool *tool)
{
  (void) button;
  check (tool, gtk_editable_get_text (tool->entry), TRUE);
}

static void
picked (GObject *source, GAsyncResult *result, gpointer data)
{
  Tool *tool = data;
  g_autoptr (GtkWidget) page = tool->page;
  g_autoptr (GFile) file = tool->spec->folder ? gtk_file_dialog_select_folder_finish (GTK_FILE_DIALOG (source), result, NULL)
                                              : gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (path && gtk_widget_get_root (page) && check (tool, path, FALSE))
    gtk_editable_set_text (tool->entry, path);
}

static void
browse (GtkButton *button, Tool *tool)
{
  (void) button;
  const ToolSpec *spec = tool->spec;
  g_autoptr (GtkFileDialog) picker = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (picker, g_dpgettext2 (GETTEXT_PACKAGE, "ExternalToolsPage|", spec->picker));
  const gchar *path = gtk_editable_get_text (tool->entry);
  if (*path)
    {
      g_autoptr (GFile) initial = g_file_new_for_path (path);
      if (g_file_test (path, G_FILE_TEST_IS_DIR))
        gtk_file_dialog_set_initial_folder (picker, initial);
      else
        gtk_file_dialog_set_initial_file (picker, initial);
    }
  else if (!spec->validate)
    {
#ifdef __APPLE__
      const gchar *apps = "/Applications";
#elif defined G_OS_WIN32
      const gchar *apps = g_getenv ("ProgramFiles");
#else
      const gchar *apps = "/usr/bin";
#endif
      g_autoptr (GFile) initial = apps ? g_file_new_for_path (apps) : NULL;
      gtk_file_dialog_set_initial_folder (picker, initial);
    }
  GtkRoot *root = gtk_widget_get_root (tool->page);
  GtkWindow *parent = GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
  g_object_ref (tool->page);
  if (spec->folder)
    gtk_file_dialog_select_folder (picker, parent, NULL, picked, tool);
  else
    gtk_file_dialog_open (picker, parent, NULL, picked, tool);
}

static gboolean
apply (GtkWidget *page, GError **error)
{
  Tool *tools = g_object_get_data (G_OBJECT (page), "mesh-external-tools");
  MeshSettings *settings = page_settings (page);
  for (guint i = 0; i < G_N_ELEMENTS (specs); ++i)
    {
      const gchar *path = gtk_editable_get_text (tools[i].entry);
      g_autofree gchar *resolved = !specs[i].validate && *path ? mesh_fs_resolve_executable (path) : NULL;
      if (!write_setting (settings, specs[i].setting, g_variant_new_string (resolved ? resolved : path), error))
        return FALSE;
    }
  return TRUE;
}

MeshPageSpec
mesh_external_tools_page_new (MeshSettings *settings)
{
  GtkWidget *page = adw_preferences_page_new ();
  page_set_settings (page, settings);
  Tool *tools = g_new0 (Tool, G_N_ELEMENTS (specs));
  g_object_set_data_full (G_OBJECT (page), "mesh-external-tools", tools, g_free);
  for (guint i = 0; i < G_N_ELEMENTS (specs); ++i)
    {
      const ToolSpec *spec = &specs[i];
      AdwPreferencesGroup *group = page_group (page, g_dpgettext2 (GETTEXT_PACKAGE, "ExternalToolsPage|", spec->group));
      g_autofree gchar *path = setting_string (settings, spec->setting);
      const gchar *title = spec->validate ? g_dpgettext2 (GETTEXT_PACKAGE, "ExternalToolsPage|", spec->group) : C_ ("ExternalToolsPage|", "Text Editor:");
      GtkWidget *entry = page_entry (group, title, path, FALSE);
      tools[i] = (Tool){ page, GTK_EDITABLE (entry), spec };
      GtkWidget *browse_button = gtk_button_new_from_icon_name ("document-open-symbolic");
      const gchar *browse_label = g_dpgettext2 (GETTEXT_PACKAGE, "ExternalToolsPage|", spec->picker);
      gtk_widget_set_tooltip_text (browse_button, browse_label);
      gtk_accessible_update_property (GTK_ACCESSIBLE (browse_button), GTK_ACCESSIBLE_PROPERTY_LABEL, browse_label, -1);
      gtk_widget_set_valign (browse_button, GTK_ALIGN_CENTER);
      adw_entry_row_add_suffix (ADW_ENTRY_ROW (entry), browse_button);
      g_signal_connect (browse_button, "clicked", G_CALLBACK (browse), &tools[i]);
      if (spec->validate)
        {
          GtkWidget *check_button = gtk_button_new_with_label (C_ ("ExternalToolsPage|", "Check"));
          gtk_widget_set_valign (check_button, GTK_ALIGN_CENTER);
          adw_entry_row_add_suffix (ADW_ENTRY_ROW (entry), check_button);
          g_signal_connect (check_button, "clicked", G_CALLBACK (check_clicked), &tools[i]);
        }
      if (spec->link)
        {
          g_autofree gchar *link = g_markup_printf_escaped ("<a href=\"%s\">%s</a>", spec->link, spec->link);
          page_note (group, link, TRUE);
        }
    }
  return (MeshPageSpec){ .id = "external-tools", .title = C_ ("ExternalToolsPage|", "External Tools"), .help = "Tools", .content = page, .apply = apply };
}
