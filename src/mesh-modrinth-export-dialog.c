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
#include "mesh-modrinth-instance-export-task.h"

typedef struct
{
  MeshMinecraftInstance *instance;
  GtkEntry *name;
  GtkEntry *version;
  GtkEntry *description;
  GtkEntry *file;
  GtkEntry *datapacks;
  GtkCheckButton *config;
  GtkCheckButton *mod_config;
  GtkCheckButton *resource_packs;
  GtkCheckButton *shader_packs;
  GtkCheckButton *optional;
  GtkCheckButton *include_datapacks;
  GWeakRef parent;
} ExportFields;

typedef struct
{
  GTask *completion;
  MeshTask *task;
  GWeakRef parent;
} ExportRun;

typedef struct
{
  GWeakRef dialog;
  gboolean folder;
} BrowseRequest;

static ExportFields *
fields (AdwAlertDialog *dialog)
{
  return g_object_get_data (G_OBJECT (dialog), "mesh-modrinth-export-fields");
}

static void
fields_free (gpointer data)
{
  ExportFields *view = data;
  g_weak_ref_clear (&view->parent);
  g_object_unref (view->instance);
  g_free (view);
}

static const gchar *
entry_text (GtkEntry *entry)
{
  return gtk_editable_get_text (GTK_EDITABLE (entry));
}

static const gchar *
game_root (ExportFields *view)
{
  return mesh_instance_path (MESH_INSTANCE (view->instance), MESH_INSTANCE_GAME_ROOT);
}

static void
update_response (AdwAlertDialog *dialog)
{
  ExportFields *view = fields (dialog);
  gboolean include = gtk_check_button_get_active (view->include_datapacks);
  const gchar *path = entry_text (view->datapacks);
  g_autofree gchar *directory = *path ? g_build_filename (game_root (view), path, NULL) : NULL;
  gboolean valid = *entry_text (view->name) && *entry_text (view->version) &&
                   g_str_has_suffix (entry_text (view->file), ".mrpack") && (!include || (directory && g_file_test (directory, G_FILE_TEST_IS_DIR)));
  adw_alert_dialog_set_response_enabled (dialog, "export", valid);
}

static void
entry_changed (GtkEditable *entry, AdwAlertDialog *dialog)
{
  (void) entry;
  update_response (dialog);
}

static void
pack_toggled (GtkCheckButton *button, AdwAlertDialog *dialog)
{
  (void) button;
  update_response (dialog);
}

static void
file_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  BrowseRequest *request = data;
  g_autoptr (AdwAlertDialog) dialog = g_weak_ref_get (&request->dialog);
  g_autoptr (GFile) file = request->folder
                               ? gtk_file_dialog_select_folder_finish (GTK_FILE_DIALOG (source), result, NULL)
                               : gtk_file_dialog_save_finish (GTK_FILE_DIALOG (source), result, NULL);
  if (file && dialog)
    {
      ExportFields *view = fields (dialog);
      if (request->folder)
        {
          g_autoptr (GFile) root = g_file_new_for_path (game_root (view));
          g_autofree gchar *relative = g_file_get_relative_path (root, file);
          if (relative)
            gtk_editable_set_text (GTK_EDITABLE (view->datapacks), relative);
        }
      else
        {
          g_autofree gchar *path = g_file_get_path (file);
          if (path)
            gtk_editable_set_text (GTK_EDITABLE (view->file), path);
        }
    }
  g_weak_ref_clear (&request->dialog);
  g_free (request);
}

static void
browse (GtkButton *button, AdwAlertDialog *dialog)
{
  ExportFields *view = fields (dialog);
  gboolean folder = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "mesh-export-folder"));
  g_autoptr (GtkFileDialog) chooser = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (chooser, (folder ? C_ ("ModrinthExportDialog|", "Select global datapacks folder") : C_ ("ModrinthExportDialog|", "Select modpack file")));
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (dialog));
  GtkWindow *parent = GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
  g_autoptr (GFile) directory = g_file_new_for_path (folder ? game_root (view) : g_get_home_dir ());
  gtk_file_dialog_set_initial_folder (chooser, directory);
  BrowseRequest *request = g_new0 (BrowseRequest, 1);
  request->folder = folder;
  g_weak_ref_init (&request->dialog, dialog);
  if (folder)
    gtk_file_dialog_select_folder (chooser, parent, NULL, file_chosen, request);
  else
    {
      g_autofree gchar *base = mesh_fs_clean_filename (entry_text (view->name), '_');
      g_autofree gchar *name = g_strconcat (base, ".mrpack", NULL);
      gtk_file_dialog_set_initial_name (chooser, name);
      g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
      gtk_file_filter_set_name (filter, "Modrinth modpacks (*.mrpack)");
      gtk_file_filter_add_pattern (filter, "*.mrpack");
      g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
      g_list_store_append (filters, filter);
      gtk_file_dialog_set_filters (chooser, G_LIST_MODEL (filters));
      gtk_file_dialog_save (chooser, parent, NULL, file_chosen, request);
    }
}

static void
finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  ExportRun *run = data;
  g_autoptr (GtkWidget) parent = g_weak_ref_get (&run->parent);
  g_autoptr (GError) error = NULL;
  if (mesh_progress_dialog_run_finish (result, &error))
    {
      g_auto (GStrv) warnings = mesh_task_warnings (run->task);
      if (warnings && warnings[0] && parent)
        {
          g_autofree gchar *message = g_strjoinv ("\n", warnings);
          mesh_custom_message_box_show (parent, C_ ("ModrinthExportDialog|", "Warnings"), message);
        }
      g_task_return_boolean (run->completion, TRUE);
    }
  else
    {
      if (parent && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        {
          glong length = g_utf8_strlen (error->message, -1);
          g_autofree gchar *part = length > 1000 ? g_utf8_substring (error->message, 0, 1000) : NULL;
          g_autofree gchar *message = part ? g_strconcat (part, "...", NULL) : NULL;
          mesh_custom_message_box_show (parent, C_ ("ModrinthExportDialog|", "Error"), message ? message : error->message);
        }
      g_task_return_error (run->completion, g_steal_pointer (&error));
    }
  g_weak_ref_clear (&run->parent);
  g_object_unref (run->task);
  g_object_unref (run->completion);
  g_free (run);
}

static void
start_export (ExportRun *run)
{
  g_autoptr (GtkWidget) parent = g_weak_ref_get (&run->parent);
  mesh_progress_dialog_run_async (parent, run->task, C_ ("ModrinthExportDialog|", "Stop"), g_task_get_cancellable (run->completion), finished, run);
}

static void
warning_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  start_export (data);
}

static void
answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) completion = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_task_return_error_if_cancelled (completion))
    return;
  if (g_strcmp0 (response, "export") != 0)
    {
      g_task_return_boolean (completion, FALSE);
      return;
    }

  ExportFields *view = fields (dialog);
  g_autoptr (GtkWidget) parent = g_weak_ref_get (&view->parent);
  MeshPackProfile *profile = mesh_minecraft_instance_profile (view->instance);
  g_autoptr (GError) error = NULL;
  if (!mesh_pack_profile_reload (profile, &error))
    {
      if (parent)
        mesh_custom_message_box_show (parent, C_ ("ModrinthExportDialog|", "Error"), error->message);
      g_task_return_error (completion, g_steal_pointer (&error));
      return;
    }
  const MeshModrinthInstanceExportOptions options = {
    .pack = {
        .instance_root = mesh_instance_root (MESH_INSTANCE (view->instance)),
        .game_root = game_root (view),
        .output = entry_text (view->file),
        .name = entry_text (view->name),
        .version = entry_text (view->version),
        .description = entry_text (view->description),
        .disabled_optional = gtk_check_button_get_active (view->optional),
    },
    .include_game_config = gtk_check_button_get_active (view->config),
    .include_mod_configs = gtk_check_button_get_active (view->mod_config),
    .include_resource_packs = gtk_check_button_get_active (view->resource_packs),
    .include_shader_packs = gtk_check_button_get_active (view->shader_packs),
    .datapacks_path = gtk_check_button_get_active (view->include_datapacks) ? entry_text (view->datapacks) : NULL,
  };
  ExportRun *run = g_new0 (ExportRun, 1);
  run->completion = g_steal_pointer (&completion);
  run->task = mesh_modrinth_instance_export_new (&options);
  g_weak_ref_init (&run->parent, parent);

  g_autoptr (GString) warnings = g_string_new (NULL);
  GListModel *items = mesh_pack_profile_model (profile);
  for (guint i = 0; i < g_list_model_get_n_items (items); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (items, i);
      if (mesh_component_custom (component))
        {
          const gchar *args[] = { mesh_component_name (component), NULL };
          g_autofree gchar *warning = mesh_format (C_ ("ModrinthExportDialog|", "Instance contains a custom component: %1\nThis cannot be exported to a Modrinth pack; the exported pack may not work correctly!"), args);
          if (warnings->len)
            g_string_append (warnings, "\n\n");
          g_string_append (warnings, warning);
        }
    }
  if (warnings->len && parent)
    {
      AdwAlertDialog *warning = mesh_custom_message_box_new (C_ ("ModrinthExportDialog|", "Warning"), warnings->str, FALSE);
      adw_alert_dialog_add_response (warning, "ok", _ ("OK"));
      adw_alert_dialog_set_close_response (warning, "ok");
      adw_alert_dialog_set_default_response (warning, "ok");
      adw_alert_dialog_choose (warning, parent, g_task_get_cancellable (run->completion), warning_answered, run);
    }
  else
    start_export (run);
}

static GtkCheckButton *
checkbox (GtkBox *box, const gchar *label, gboolean active)
{
  GtkWidget *check = gtk_check_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "ModrinthExportDialog|", label));
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), active);
  gtk_box_append (box, check);
  return GTK_CHECK_BUTTON (check);
}

static GtkEntry *
field (GtkBox *box, const gchar *label, const gchar *text, gboolean with_browse, gboolean folder, AdwAlertDialog *dialog)
{
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *title = label ? gtk_label_new (g_dpgettext2 (GETTEXT_PACKAGE, "ModrinthExportDialog|", label)) : NULL;
  GtkEntry *entry = GTK_ENTRY (gtk_entry_new ());
  gtk_widget_set_hexpand (GTK_WIDGET (entry), TRUE);
  gtk_editable_set_text (GTK_EDITABLE (entry), text ? text : "");
  if (title)
    {
      gtk_accessible_update_relation (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_RELATION_LABELLED_BY, title, NULL, -1);
      gtk_box_append (GTK_BOX (row), title);
    }
  gtk_box_append (GTK_BOX (row), GTK_WIDGET (entry));
  if (with_browse)
    {
      GtkWidget *button = gtk_button_new_with_label (C_ ("ModrinthExportDialog|", "Browse..."));
      g_object_set_data (G_OBJECT (button), "mesh-export-folder", GINT_TO_POINTER (folder));
      g_signal_connect_object (button, "clicked", G_CALLBACK (browse), dialog, 0);
      gtk_box_append (GTK_BOX (row), button);
    }
  gtk_box_append (box, row);
  g_signal_connect_object (entry, "changed", G_CALLBACK (entry_changed), dialog, 0);
  return entry;
}

void
mesh_modrinth_export_dialog_choose (GtkWidget *parent, MeshMinecraftInstance *instance, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) completion = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (completion))
    return;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("ModrinthExportDialog|", "Export Modrinth modpack"), NULL));
  adw_dialog_set_content_width (ADW_DIALOG (dialog), 580);
  ExportFields *view = g_new0 (ExportFields, 1);
  view->instance = g_object_ref (instance);
  g_weak_ref_init (&view->parent, parent);
  g_object_set_data_full (G_OBJECT (dialog), "mesh-modrinth-export-fields", view, fields_free);

  GtkBox *content = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 12));
  GtkWidget *meta = gtk_frame_new (C_ ("ModrinthExportDialog|", "Metadata"));
  GtkBox *meta_box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 6));
  g_autofree gchar *name = mesh_instance_name (MESH_INSTANCE (instance));
  view->name = field (meta_box, NC_ ("ModrinthExportDialog|", "Name"), name, FALSE, FALSE, dialog);
  view->version = field (meta_box, NC_ ("ModrinthExportDialog|", "Version"), "1.0", FALSE, FALSE, dialog);
  view->description = field (meta_box, NC_ ("ModrinthExportDialog|", "Description"), "", FALSE, FALSE, dialog);
  gtk_frame_set_child (GTK_FRAME (meta), GTK_WIDGET (meta_box));
  gtk_box_append (content, meta);

  GtkWidget *options = gtk_frame_new (C_ ("ModrinthExportDialog|", "Export Options"));
  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 6));
  view->file = field (box, NC_ ("ModrinthExportDialog|", "File"), "", TRUE, FALSE, dialog);
  view->config = checkbox (box, NC_ ("ModrinthExportDialog|", "Include Minecraft config"), TRUE);
  view->mod_config = checkbox (box, NC_ ("ModrinthExportDialog|", "Include mod configs"), TRUE);
  view->resource_packs = checkbox (box, NC_ ("ModrinthExportDialog|", "Include resource packs"), FALSE);
  view->shader_packs = checkbox (box, NC_ ("ModrinthExportDialog|", "Include shader packs"), FALSE);
  view->optional = checkbox (box, NC_ ("ModrinthExportDialog|", "Treat disabled mods, shaders and resource packs as optional"), FALSE);
  gtk_widget_set_tooltip_text (GTK_WIDGET (view->optional), C_ ("ModrinthExportDialog|", "If enabled, all mods, shaders and resource packs that are available on Modrinth will be treated as optional on both client and server. Files that are unavailable on Modrinth will simply retain the \".disabled\" extension as Modrinth packs don't support optional overrides."));
  view->include_datapacks = checkbox (box, NC_ ("ModrinthExportDialog|", "Include global datapacks folder:"), FALSE);
  gtk_widget_set_tooltip_text (GTK_WIDGET (view->include_datapacks), C_ ("ModrinthExportDialog|", "Use this if your modpack contains a mod which adds global datapacks."));
  view->datapacks = field (box, NULL, "", TRUE, TRUE, dialog);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->datapacks), GTK_ACCESSIBLE_RELATION_LABELLED_BY, view->include_datapacks, NULL, -1);
  g_signal_connect_object (view->include_datapacks, "toggled", G_CALLBACK (pack_toggled), dialog, 0);
  g_object_bind_property (view->include_datapacks, "active", gtk_widget_get_parent (GTK_WIDGET (view->datapacks)), "sensitive", G_BINDING_SYNC_CREATE);
  gtk_frame_set_child (GTK_FRAME (options), GTK_WIDGET (box));
  gtk_box_append (content, options);
  adw_alert_dialog_set_extra_child (dialog, GTK_WIDGET (content));

  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "export", _ ("OK"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "export");
  adw_alert_dialog_set_response_appearance (dialog, "export", ADW_RESPONSE_SUGGESTED);
  update_response (dialog);
  adw_alert_dialog_choose (dialog, parent, cancel, answered, g_steal_pointer (&completion));
}

gboolean
mesh_modrinth_export_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}
