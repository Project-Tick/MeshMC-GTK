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

#include "mesh-desktop-integration.h"
#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-file-system.h"
#include "mesh-settings-page.h"

typedef struct
{
  GtkWidget *page;
  GtkEditable *path;
  guint index;
} Folder;

typedef struct
{
  Folder folders[4];
  GtkListBox *additional;
  GtkWidget *remove;
  AdwSwitchRow *reset, *shown;
  GtkDropDown *sort;
  AdwPreferencesGroup *menu_group;
  GtkLabel *menu_status;
  GtkWidget *use_copy;
  AdwSwitchRow *console[4];
  GtkFontDialogButton *font;
  AdwSpinRow *font_size, *line_limit;
  gchar *binary_root;
  void (*restart) (gpointer);
  gpointer restart_data;
} LauncherPage;

static const gchar *const folder_keys[] = { "InstanceDir", "CentralModsDir", "IconsDir", "SkinsDir" };
static const gchar *const folder_labels[] = { NC_ ("LauncherPage|", "Instances"), NC_ ("LauncherPage|", "Mods"), NC_ ("LauncherPage|", "Icons"), NC_ ("LauncherPage|", "Skins") };
static const gchar *const folder_titles[] = { NC_ ("LauncherPage|", "Instance Folder"), NC_ ("LauncherPage|", "Mods Folder"), NC_ ("LauncherPage|", "Icons Folder"), NC_ ("LauncherPage|", "Skins Folder"), NC_ ("LauncherPage|", "Add Instance Folder") };
static const gchar *const console_keys[] = { "ShowConsole", "AutoCloseConsole", "ShowConsoleOnError", "ConsoleOverflowStop" };
static const gchar *const console_labels[] = { NC_ ("LauncherPage|", "Show console while the game is running?"), NC_ ("LauncherPage|", "Automatically close console when the game quits?"),
                                               NC_ ("LauncherPage|", "Show console when the game crashes?"), NC_ ("LauncherPage|", "Stop logging when log overflows") };

static LauncherPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-launcher-settings");
}

static void
free_view (gpointer data)
{
  LauncherPage *view = data;
  g_free (view->binary_root);
  g_free (view);
}

static gboolean
apply (GtkWidget *page, GError **error)
{
  LauncherPage *view = view_for (page);
  MeshSettings *settings = page_settings (page);
  gboolean shown = adw_switch_row_get_active (view->shown);
  if (!write_setting (settings, "ApplicationsMenuEntry", g_variant_new_boolean (shown), error))
    return FALSE;
  if (gtk_widget_get_visible (GTK_WIDGET (view->menu_group)) &&
      !mesh_desktop_menu_update (view->binary_root, shown, NULL, error))
    return FALSE;
  if (adw_switch_row_get_active (view->reset) &&
      (!write_setting (settings, "ShownNotifications", g_variant_new_string (""), error) ||
       !write_setting (settings, "ConfirmLogClear", g_variant_new_boolean (TRUE), error)))
    return FALSE;
  for (guint i = 0; i < G_N_ELEMENTS (console_keys); ++i)
    if (!write_setting (settings, console_keys[i], g_variant_new_boolean (adw_switch_row_get_active (view->console[i])), error))
      return FALSE;
  if (!write_setting (settings, "ConsoleMaxLines", g_variant_new_int32 ((gint) adw_spin_row_get_value (view->line_limit)), error))
    return FALSE;
  const PangoFontDescription *font = gtk_font_dialog_button_get_font_desc (view->font);
  const gchar *family = font ? pango_font_description_get_family (font) : NULL;
  if (!write_setting (settings, "ConsoleFont", g_variant_new_string (family ? family : ""), error) ||
      !write_setting (settings, "ConsoleFontSize", g_variant_new_int32 ((gint) adw_spin_row_get_value (view->font_size)), error))
    return FALSE;
  for (guint i = 0; i < G_N_ELEMENTS (folder_keys); ++i)
    if (!write_setting (settings, folder_keys[i], g_variant_new_string (gtk_editable_get_text (view->folders[i].path)), error))
      return FALSE;
  g_autoptr (GPtrArray) paths = g_ptr_array_new ();
  for (GtkWidget *row = gtk_widget_get_first_child (GTK_WIDGET (view->additional)); row; row = gtk_widget_get_next_sibling (row))
    g_ptr_array_add (paths, g_object_get_data (G_OBJECT (row), "mesh-instance-folder"));
  g_ptr_array_add (paths, NULL);
  g_autofree gchar *encoded = mesh_instance_list_encode_roots ((const gchar *const *) paths->pdata);
  return write_setting (settings, "AdditionalInstanceDirs", g_variant_new_string (encoded), error) &&
         write_setting (settings, "InstSortMode", g_variant_new_string (gtk_drop_down_get_selected (view->sort) == 0 ? "LastLaunch" : "Name"), error);
}

static void
menu_update (GtkWidget *page)
{
  LauncherPage *view = view_for (page);
  g_auto (MeshMenuStatus) status = mesh_desktop_menu_status (view->binary_root, NULL);
  gtk_widget_set_visible (GTK_WIDGET (view->menu_group), status.state != MESH_MENU_UNSUPPORTED);
  gboolean usable = status.state == MESH_MENU_OURS || status.state == MESH_MENU_OTHER;
  gtk_widget_set_sensitive (GTK_WIDGET (view->shown), usable);
  gtk_widget_set_visible (view->use_copy, status.state == MESH_MENU_OTHER);
  g_autofree gchar *other = status.other && *status.other ? mesh_format (C_ ("LauncherPage|", "The applications menu starts another copy of MeshMC, in %1."), (const gchar *[]){ status.other, NULL })
                                                          : NULL;
  const gchar *text = "";
  switch (status.state)
    {
    case MESH_MENU_UNSUPPORTED:
      break;
    case MESH_MENU_UNAVAILABLE:
      text = status.why;
      break;
    case MESH_MENU_PACKAGED:
      text = C_ ("LauncherPage|", "MeshMC is installed as a package here: the package provides its applications menu entry.");
      break;
    case MESH_MENU_OURS:
      text = adw_switch_row_get_active (view->shown) ? C_ ("LauncherPage|", "The applications menu starts this copy of MeshMC.") : C_ ("LauncherPage|", "MeshMC is hidden from the applications menu. Its entry stays, to give MeshMC's windows their icon.");
      break;
    case MESH_MENU_OTHER:
      text = other ? other : C_ ("LauncherPage|", "The applications menu has an entry for MeshMC that MeshMC didn't make. It is left as it is.");
      break;
    }
  gtk_label_set_text (view->menu_status, text ? text : "");
}

static void
shown_changed (AdwSwitchRow *row, GParamSpec *property, GtkWidget *page)
{
  (void) row;
  (void) property;
  menu_update (page);
}

static void
take_over (GtkButton *button, GtkWidget *page)
{
  (void) button;
  LauncherPage *view = view_for (page);
  g_autoptr (GError) error = NULL;
  if (!mesh_desktop_menu_take_over (view->binary_root, adw_switch_row_get_active (view->shown), NULL, &error))
    mesh_custom_message_box_show (page, C_ ("LauncherPage|", "Applications menu"), error->message);
  menu_update (page);
}

static void
folder_open (GtkButton *button, Folder *folder)
{
  (void) button;
  g_autoptr (GError) error = NULL;
  if (!mesh_desktop_open_directory (gtk_editable_get_text (folder->path), &error) && error)
    mesh_custom_message_box_show (folder->page, g_dpgettext2 (GETTEXT_PACKAGE, "LauncherPage|", folder_titles[folder->index]), error->message);
}

static void
append_folder (LauncherPage *view, const gchar *path)
{
  GtkWidget *row = gtk_list_box_row_new ();
  GtkWidget *label = gtk_label_new (path);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_MIDDLE);
  gtk_label_set_selectable (GTK_LABEL (label), TRUE);
  gtk_widget_set_margin_start (label, 8);
  gtk_widget_set_margin_end (label, 8);
  gtk_widget_set_margin_top (label, 6);
  gtk_widget_set_margin_bottom (label, 6);
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), label);
  g_object_set_data_full (G_OBJECT (row), "mesh-instance-folder", g_strdup (path), g_free);
  gtk_list_box_append (view->additional, row);
}

typedef struct
{
  GtkWidget *page;
  gchar *path;
} FolderConfirmation;

static void
path_confirmation (GObject *source, GAsyncResult *result, gpointer data)
{
  FolderConfirmation *confirm = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_strcmp0 (response, "yes") == 0)
    gtk_editable_set_text (view_for (confirm->page)->folders[0].path, confirm->path);
  g_object_unref (confirm->page);
  g_free (confirm->path);
  g_free (confirm);
}

static void
accept_folder (GtkWidget *page, guint index, const gchar *path)
{
  LauncherPage *view = view_for (page);
  if (index != 0 && index < G_N_ELEMENTS (folder_keys))
    {
      gtk_editable_set_text (view->folders[index].path, path);
      return;
    }
  gboolean unsafe = mesh_fs_java_path_problem (path);
  if (index == 0)
    {
      if (!unsafe)
        {
          gtk_editable_set_text (view->folders[0].path, path);
          return;
        }
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("LauncherPage|", "Invalid Instance Folder"),
                                                                       C_ ("LauncherPage|", "You're trying to specify an instance folder which's path contains at least one '!'. Java is known to cause problems if that is the case, your instances (probably) won't start!")));
      adw_alert_dialog_add_responses (dialog, "no", _ ("No"), "yes", _ ("Yes"), NULL);
      adw_alert_dialog_set_close_response (dialog, "no");
      adw_alert_dialog_set_default_response (dialog, "no");
      FolderConfirmation *confirm = g_new0 (FolderConfirmation, 1);
      confirm->page = g_object_ref (page);
      confirm->path = g_strdup (path);
      adw_alert_dialog_choose (dialog, page, NULL, path_confirmation, confirm);
      return;
    }
  if (unsafe)
    {
      mesh_custom_message_box_show (page, C_ ("LauncherPage|", "Invalid Instance Folder"),
                                    C_ ("LauncherPage|", "Choose a folder without an exclamation mark. Java may fail to launch from this folder."));
      return;
    }
  g_autofree gchar *primary = g_canonicalize_filename (gtk_editable_get_text (view->folders[0].path), NULL);
  if (g_strcmp0 (path, primary) == 0)
    return;
  for (GtkWidget *row = gtk_widget_get_first_child (GTK_WIDGET (view->additional)); row; row = gtk_widget_get_next_sibling (row))
    if (g_strcmp0 (g_object_get_data (G_OBJECT (row), "mesh-instance-folder"), path) == 0)
      return;
  append_folder (view, path);
}

static void
folder_picked (GObject *source, GAsyncResult *result, gpointer data)
{
  Folder *request = data;
  g_autoptr (GtkWidget) page = request->page;
  g_autoptr (GFile) file = gtk_file_dialog_select_folder_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (path && gtk_widget_get_root (page))
    {
      g_autofree gchar *normalized = mesh_fs_normalize (path);
      accept_folder (page, request->index, normalized);
    }
  g_free (request);
}

static void
choose_folder (GtkWidget *page, guint index, const gchar *path)
{
  g_autoptr (GtkFileDialog) picker = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (picker, g_dpgettext2 (GETTEXT_PACKAGE, "LauncherPage|", folder_titles[index]));
  if (path && *path && g_file_test (path, G_FILE_TEST_IS_DIR))
    {
      g_autoptr (GFile) initial = g_file_new_for_path (path);
      gtk_file_dialog_set_initial_folder (picker, initial);
    }
  Folder *request = g_new0 (Folder, 1);
  request->page = g_object_ref (page);
  request->index = index;
  GtkRoot *root = gtk_widget_get_root (page);
  gtk_file_dialog_select_folder (picker, GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL, NULL, folder_picked, request);
}

static void
browse (GtkButton *button, Folder *folder)
{
  (void) button;
  choose_folder (folder->page, folder->index, gtk_editable_get_text (folder->path));
}

static void
add (GtkButton *button, GtkWidget *page)
{
  (void) button;
  choose_folder (page, G_N_ELEMENTS (folder_keys), NULL);
}

static void
remove_selected (GtkButton *button, GtkWidget *page)
{
  (void) button;
  GtkListBox *list = view_for (page)->additional;
  GtkListBoxRow *row = gtk_list_box_get_selected_row (list);
  if (row)
    gtk_list_box_remove (list, GTK_WIDGET (row));
}

static void
folder_selected (GtkListBox *list, GtkListBoxRow *row, GtkWidget *page)
{
  (void) list;
  gtk_widget_set_sensitive (view_for (page)->remove, row != NULL);
}

static void
migrate (GtkButton *button, GtkWidget *page)
{
  (void) button;
  LauncherPage *view = view_for (page);
  g_autoptr (GError) error = NULL;
  if (!mesh_fs_remove ("dontmovemacdata", &error))
    mesh_custom_message_box_show (page, C_ ("LauncherPage|", "Move the data to new location (will restart the launcher)"), error->message);
  else if (view->restart)
    view->restart (view->restart_data);
}

static GtkWidget *
control (const gchar *label, GCallback callback, gpointer data)
{
  GtkWidget *button = gtk_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "LauncherPage|", label));
  g_signal_connect (button, "clicked", callback, data);
  return button;
}

MeshPageSpec
mesh_launcher_page_new (MeshSettings *settings, const gchar *binary_root, void (*restart) (gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  page_set_settings (page, settings);
  LauncherPage *view = g_new0 (LauncherPage, 1);
  view->binary_root = g_strdup (binary_root);
  view->restart = restart;
  view->restart_data = data;
  g_object_set_data_full (G_OBJECT (page), "mesh-launcher-settings", view, free_view);

  GtkStack *stack = GTK_STACK (gtk_stack_new ());
  GtkWidget *switcher = gtk_stack_switcher_new ();
  gtk_stack_switcher_set_stack (GTK_STACK_SWITCHER (switcher), stack);
  gtk_widget_set_halign (switcher, GTK_ALIGN_CENTER);
  gtk_widget_set_vexpand (GTK_WIDGET (stack), TRUE);
  gtk_box_append (GTK_BOX (page), switcher);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (stack));

  GtkWidget *features = adw_preferences_page_new ();
  gtk_stack_add_titled (stack, features, "features", C_ ("LauncherPage|", "Features"));
  AdwPreferencesGroup *folders = page_group (features, C_ ("LauncherPage|", "Folders"));
  for (guint i = 0; i < G_N_ELEMENTS (folder_keys); ++i)
    {
      g_autofree gchar *value = setting_string (settings, folder_keys[i]);
      GtkWidget *row = page_entry (folders, g_dpgettext2 (GETTEXT_PACKAGE, "LauncherPage|", folder_labels[i]), value, FALSE);
      view->folders[i] = (Folder){ page, GTK_EDITABLE (row), i };
      GtkWidget *pick = control (NC_ ("LauncherPage|", "..."), G_CALLBACK (browse), &view->folders[i]);
      gtk_widget_set_tooltip_text (pick, g_dpgettext2 (GETTEXT_PACKAGE, "LauncherPage|", folder_titles[i]));
      GtkWidget *open = control (NC_ ("LauncherPage|", "Open"), G_CALLBACK (folder_open), &view->folders[i]);
      gtk_widget_set_valign (pick, GTK_ALIGN_CENTER);
      gtk_widget_set_valign (open, GTK_ALIGN_CENTER);
      adw_entry_row_add_suffix (ADW_ENTRY_ROW (row), pick);
      adw_entry_row_add_suffix (ADW_ENTRY_ROW (row), open);
    }

  AdwPreferencesGroup *extra = page_group (features, C_ ("LauncherPage|", "Additional instance folders:"));
  view->additional = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_widget_add_css_class (GTK_WIDGET (view->additional), "boxed-list");
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroll), 96);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroll), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (view->additional));
  adw_preferences_group_add (extra, scroll);
  g_autofree gchar *encoded = setting_string (settings, "AdditionalInstanceDirs");
  g_auto (GStrv) roots = mesh_instance_list_decode_roots (encoded);
  for (guint i = 0; roots && roots[i]; ++i)
    append_folder (view, roots[i]);
  GtkBox *buttons = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6));
  gtk_box_append (buttons, control (NC_ ("LauncherPage|", "Add…"), G_CALLBACK (add), page));
  view->remove = control (NC_ ("LauncherPage|", "Remove"), G_CALLBACK (remove_selected), page);
  gtk_widget_set_sensitive (view->remove, FALSE);
  gtk_box_append (buttons, view->remove);
  adw_preferences_group_add (extra, GTK_WIDGET (buttons));
  g_signal_connect_object (view->additional, "row-selected", G_CALLBACK (folder_selected), page, 0);
  if (restart && g_file_test ("dontmovemacdata", G_FILE_TEST_EXISTS))
    adw_preferences_group_add (page_group (features, NULL),
                               control (NC_ ("LauncherPage|", "Move the data to new location (will restart the launcher)"), G_CALLBACK (migrate), page));

  GtkWidget *interface = adw_preferences_page_new ();
  gtk_stack_add_titled (stack, interface, "interface", C_ ("LauncherPage|", "User Interface"));
  view->reset = ADW_SWITCH_ROW (page_switch (page_group (interface, C_ ("LauncherPage|", "Launcher notifications")), C_ ("LauncherPage|", "Reset hidden notifications"), FALSE));
  AdwPreferencesGroup *sort = page_group (interface, C_ ("LauncherPage|", "Instance view sorting mode"));
  g_autofree gchar *selected = setting_string (settings, "InstSortMode");
  view->sort = GTK_DROP_DOWN (gtk_drop_down_new_from_strings ((const gchar *[]){ C_ ("LauncherPage|", "By last launched"), C_ ("LauncherPage|", "By name"), NULL }));
  gtk_drop_down_set_selected (view->sort, g_str_equal (selected, "LastLaunch") ? 0 : 1);
  adw_preferences_group_add (sort, GTK_WIDGET (view->sort));
  view->menu_group = page_group (interface, C_ ("LauncherPage|", "Applications menu"));
  view->shown = ADW_SWITCH_ROW (page_switch (view->menu_group, C_ ("LauncherPage|", "Show MeshMC in the applications menu"),
                                             setting_boolean (settings, "ApplicationsMenuEntry")));
  view->menu_status = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_wrap (view->menu_status, TRUE);
  gtk_label_set_xalign (view->menu_status, 0);
  adw_preferences_group_add (view->menu_group, GTK_WIDGET (view->menu_status));
  view->use_copy = control (NC_ ("LauncherPage|", "Use this copy"), G_CALLBACK (take_over), page);
  gtk_widget_set_halign (view->use_copy, GTK_ALIGN_START);
  adw_preferences_group_add (view->menu_group, view->use_copy);
  g_signal_connect_object (view->shown, "notify::active", G_CALLBACK (shown_changed), page, 0);
  menu_update (page);

  GtkWidget *console = adw_preferences_page_new ();
  gtk_stack_add_titled (stack, console, "console", C_ ("LauncherPage|", "Console"));
  AdwPreferencesGroup *console_options = page_group (console, C_ ("LauncherPage|", "Console Settings"));
  AdwPreferencesGroup *limit = page_group (console, C_ ("LauncherPage|", "History limit"));
  for (guint i = 0; i < G_N_ELEMENTS (console_keys); ++i)
    view->console[i] = ADW_SWITCH_ROW (page_switch (i < 3 ? console_options : limit, g_dpgettext2 (GETTEXT_PACKAGE, "LauncherPage|", console_labels[i]),
                                                    setting_boolean (settings, console_keys[i])));
  GtkWidget *font_row = adw_action_row_new ();
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (font_row), C_ ("AppearancePage|", "Font"));
  view->font = GTK_FONT_DIALOG_BUTTON (gtk_font_dialog_button_new (gtk_font_dialog_new ()));
  gtk_font_dialog_button_set_level (view->font, GTK_FONT_LEVEL_FAMILY);
  gtk_widget_set_valign (GTK_WIDGET (view->font), GTK_ALIGN_CENTER);
  g_autofree gchar *font = setting_string (settings, "ConsoleFont");
  g_autoptr (PangoFontDescription) description = pango_font_description_new ();
  if (*font)
    pango_font_description_set_family (description, font);
  gtk_font_dialog_button_set_font_desc (view->font, description);
  adw_action_row_add_suffix (ADW_ACTION_ROW (font_row), GTK_WIDGET (view->font));
  adw_preferences_group_add (console_options, font_row);
  gint size = setting_integer (settings, "ConsoleFontSize");
  view->font_size = ADW_SPIN_ROW (page_spin (console_options, C_ ("AppearancePage|", "Font size"), 5, 16, size > 0 ? size : 11));
  view->line_limit = ADW_SPIN_ROW (page_spin (limit, C_ ("LauncherPage|", "History limit"), 10000, 1000000, setting_integer (settings, "ConsoleMaxLines")));
  adw_spin_row_set_numeric (view->line_limit, TRUE);
  return (MeshPageSpec){
    .id = "launcher-settings",
    .title = C_ ("LauncherPage|", "Launcher"),
    .help = "Launcher-settings",
    .apply = apply,
    .content = page,
  };
}
