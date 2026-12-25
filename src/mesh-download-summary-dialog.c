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

typedef struct
{
  MeshDownloadItem *download;
  GtkCheckButton *check;
  GtkExpander *expander;
} DownloadRow;

typedef struct
{
  GtkBox *list;
  GtkCheckButton *all;
  GtkWidget *toggle_dependencies;
  GPtrArray *rows;
  gboolean syncing;
  gboolean dependencies_checked;
} SummaryDialog;

static gchar *
format (const gchar *message, const gchar *value)
{
  const gchar *args[] = { value ? value : "", NULL };
  return mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, "DownloadSummaryDialog|", message), args);
}

static void
row_free (gpointer data)
{
  DownloadRow *row = data;
  mesh_download_item_free (row->download);
  g_free (row);
}

static void
summary_free (gpointer data)
{
  SummaryDialog *summary = data;
  g_ptr_array_unref (summary->rows);
  g_free (summary);
}

static SummaryDialog *
summary_dialog (AdwAlertDialog *dialog)
{
  return g_object_get_data (G_OBJECT (dialog), "mesh-download-summary");
}

static void
update_all (SummaryDialog *summary)
{
  guint selected = 0;
  for (guint i = 0; i < summary->rows->len; ++i)
    selected += gtk_check_button_get_active (((DownloadRow *) summary->rows->pdata[i])->check) ? 1 : 0;
  summary->syncing = TRUE;
  gtk_check_button_set_inconsistent (summary->all, selected > 0 && selected < summary->rows->len);
  gtk_check_button_set_active (summary->all, selected > 0);
  summary->syncing = FALSE;
}

static void
item_toggled (GtkCheckButton *check, AdwAlertDialog *dialog)
{
  (void) check;
  SummaryDialog *summary = summary_dialog (dialog);
  if (!summary->syncing)
    update_all (summary);
}

static void
all_toggled (GtkCheckButton *check, AdwAlertDialog *dialog)
{
  SummaryDialog *summary = summary_dialog (dialog);
  if (summary->syncing)
    return;
  gboolean active = gtk_check_button_get_active (check);
  summary->syncing = TRUE;
  for (guint i = 0; i < summary->rows->len; ++i)
    gtk_check_button_set_active (((DownloadRow *) summary->rows->pdata[i])->check, active);
  summary->syncing = FALSE;
  update_all (summary);
}

static void
toggle_details (GtkButton *button, AdwAlertDialog *dialog)
{
  (void) button;
  SummaryDialog *summary = summary_dialog (dialog);
  gboolean any = FALSE;
  for (guint i = 0; i < summary->rows->len; ++i)
    any |= gtk_expander_get_expanded (((DownloadRow *) summary->rows->pdata[i])->expander);
  for (guint i = 0; i < summary->rows->len; ++i)
    gtk_expander_set_expanded (((DownloadRow *) summary->rows->pdata[i])->expander, !any);
}

static void
toggle_dependencies (GtkButton *button, AdwAlertDialog *dialog)
{
  (void) button;
  SummaryDialog *summary = summary_dialog (dialog);
  summary->dependencies_checked = !summary->dependencies_checked;
  summary->syncing = TRUE;
  for (guint i = 0; i < summary->rows->len; ++i)
    {
      DownloadRow *row = summary->rows->pdata[i];
      if (row->download->origin->dependency)
        gtk_check_button_set_active (row->check, summary->dependencies_checked);
    }
  summary->syncing = FALSE;
  update_all (summary);
}

static GtkLabel *
append_label (GtkBox *box, const gchar *text)
{
  GtkLabel *label = GTK_LABEL (gtk_label_new (text));
  gtk_label_set_xalign (label, 0.0f);
  gtk_label_set_selectable (label, TRUE);
  gtk_label_set_wrap (label, TRUE);
  gtk_label_set_wrap_mode (label, PANGO_WRAP_WORD_CHAR);
  gtk_box_append (box, GTK_WIDGET (label));
  return label;
}

static void
detail (GtkBox *box, const gchar *message, const gchar *value)
{
  g_autofree gchar *line = format (message, value);
  append_label (box, line);
}

static void
append_download (AdwAlertDialog *dialog, const MeshDownloadItem *download, GPtrArray *requires, gboolean active, const gchar *inactive_hint)
{
  SummaryDialog *summary = summary_dialog (dialog);
  const MeshModOrigin *origin = download->origin;
  DownloadRow *row = g_new0 (DownloadRow, 1);
  row->download = mesh_download_item_copy (download);
  GtkWidget *wrapper = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  row->check = GTK_CHECK_BUTTON (gtk_check_button_new ());
  gtk_widget_set_valign (GTK_WIDGET (row->check), GTK_ALIGN_START);
  gtk_check_button_set_active (row->check, active);
  if (!active && inactive_hint)
    gtk_widget_set_tooltip_text (GTK_WIDGET (row->check), inactive_hint);
  gtk_box_append (GTK_BOX (wrapper), GTK_WIDGET (row->check));

  const gchar *name = origin->name && *origin->name ? origin->name : origin->filename;
  row->expander = GTK_EXPANDER (gtk_expander_new (name));
  gtk_widget_set_hexpand (GTK_WIDGET (row->expander), TRUE);
  gtk_accessible_update_property (GTK_ACCESSIBLE (row->check), GTK_ACCESSIBLE_PROPERTY_LABEL, name, -1);
  GtkBox *details = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 4));
  gtk_widget_set_margin_start (GTK_WIDGET (details), 20);
  detail (details, NC_ ("DownloadSummaryDialog|", "Filename: %1"), origin->filename);
  const gchar *provider = g_strcmp0 (origin->platform, "modrinth") == 0     ? "Modrinth"
                          : g_strcmp0 (origin->platform, "curseforge") == 0 ? "CurseForge"
                                                                            : origin->platform;
  detail (details, NC_ ("DownloadSummaryDialog|", "Provider: %1"), provider);
  if (requires && requires->len == 1)
    detail (details, NC_ ("DownloadSummaryDialog|", "Required by: %1"), requires->pdata[0]);
  else if (requires && requires->len)
    {
      append_label (details, C_ ("DownloadSummaryDialog|", "Required by:"));
      for (guint i = 0; i < requires->len; ++i)
        append_label (details, requires->pdata[i]);
    }
  if (download->version_type && *download->version_type)
    detail (details, NC_ ("DownloadSummaryDialog|", "Version type: %1"), download->version_type);
  if (download->browser_download_only)
    {
      GtkLabel *warning = append_label (details, C_ ("DownloadSummaryDialog|", "The author has blocked third-party downloads for this file. It will be fetched through the website instead, which does not always work."));
      gtk_widget_add_css_class (GTK_WIDGET (warning), "warning");
    }
  gtk_expander_set_child (row->expander, GTK_WIDGET (details));
  gtk_expander_set_expanded (row->expander, TRUE);
  gtk_box_append (GTK_BOX (wrapper), GTK_WIDGET (row->expander));
  gtk_box_append (summary->list, wrapper);

  if (origin->dependency)
    gtk_widget_set_visible (summary->toggle_dependencies, TRUE);
  g_ptr_array_add (summary->rows, row);
  g_signal_connect_object (row->check, "toggled", G_CALLBACK (item_toggled), dialog, 0);
}

static gint
download_by_name (gconstpointer a, gconstpointer b)
{
  const MeshDownloadItem *left = *(MeshDownloadItem *const *) a;
  const MeshDownloadItem *right = *(MeshDownloadItem *const *) b;
  return g_ascii_strcasecmp (left->origin->name ? left->origin->name : "", right->origin->name ? right->origin->name : "");
}

static gint
dependency_by_name (gconstpointer a, gconstpointer b)
{
  const MeshResolvedDependency *left = *(MeshResolvedDependency *const *) a;
  const MeshResolvedDependency *right = *(MeshResolvedDependency *const *) b;
  return g_ascii_strcasecmp (left->name ? left->name : "", right->name ? right->name : "");
}

static GPtrArray *
sorted_view (const GPtrArray *items, GCompareFunc compare)
{
  GPtrArray *ordered = g_ptr_array_sized_new (items ? items->len : 0);
  for (guint i = 0; items && i < items->len; ++i)
    g_ptr_array_add (ordered, items->pdata[i]);
  g_ptr_array_sort (ordered, compare);
  return ordered;
}

static void
answer (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_task_return_error_if_cancelled (task))
    return;
  GPtrArray *plan = NULL;
  if (g_strcmp0 (response, "ok") == 0)
    {
      SummaryDialog *summary = summary_dialog (dialog);
      plan = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
      for (guint i = 0; i < summary->rows->len; ++i)
        {
          DownloadRow *row = summary->rows->pdata[i];
          if (gtk_check_button_get_active (row->check))
            g_ptr_array_add (plan, mesh_download_item_copy (row->download));
        }
    }
  g_task_return_pointer (task, plan, (GDestroyNotify) g_ptr_array_unref);
}

void
mesh_download_summary_dialog_choose (GtkWidget *parent, const GPtrArray *selected, const GPtrArray *dependencies, MeshContentType type, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  const gchar *contents = _ (mesh_content_type_noun (type, TRUE));
  g_autofree gchar *title = format (NC_ ("DownloadSummaryDialog|", "Confirm %1 selection"), contents);
  g_autofree gchar *explain = format (NC_ ("DownloadSummaryDialog|", "You're about to download the following %1:"), contents);
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (title, explain));
  adw_dialog_set_content_width (ADW_DIALOG (dialog), 500);
  SummaryDialog *summary = g_new0 (SummaryDialog, 1);
  summary->rows = g_ptr_array_new_with_free_func (row_free);
  summary->dependencies_checked = TRUE;
  g_object_set_data_full (G_OBJECT (dialog), "mesh-download-summary", summary, summary_free);

  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  GtkWidget *head = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *expand = gtk_button_new_from_icon_name ("pan-down-symbolic");
  const gchar *details_label = C_ ("DownloadSummaryDialog|", "Toggle Download Details");
  gtk_widget_set_tooltip_text (expand, details_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (expand), GTK_ACCESSIBLE_PROPERTY_LABEL, details_label, -1);
  summary->all = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (contents));
  gtk_box_append (GTK_BOX (head), expand);
  gtk_box_append (GTK_BOX (head), GTK_WIDGET (summary->all));
  gtk_box_append (box, head);
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroller), 250);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  summary->list = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), GTK_WIDGET (summary->list));
  gtk_box_append (box, scroller);

  GtkBox *footer = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8));
  summary->toggle_dependencies = gtk_button_new_with_label (C_ ("DownloadSummaryDialog|", "Toggle Dependencies"));
  gtk_widget_set_visible (summary->toggle_dependencies, FALSE);
  gtk_box_append (footer, summary->toggle_dependencies);
  g_autofree gchar *checked_help = format (NC_ ("DownloadSummaryDialog|", "Only %1 with a check will be downloaded!"), contents);
  append_label (footer, checked_help);
  gtk_box_append (box, GTK_WIDGET (footer));
  adw_alert_dialog_set_extra_child (dialog, GTK_WIDGET (box));
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "ok", _ ("Download"), NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);

  g_autoptr (GPtrArray) downloads = sorted_view (selected, download_by_name);
  for (guint i = 0; i < downloads->len; ++i)
    append_download (dialog, downloads->pdata[i], NULL, TRUE, NULL);
  g_autoptr (GPtrArray) ordered = sorted_view (dependencies, dependency_by_name);
  for (guint i = 0; i < ordered->len; ++i)
    {
      const MeshResolvedDependency *dependency = ordered->pdata[i];
      if (dependency->download)
        {
          const gboolean active = dependency->required && !dependency->maybe_installed;
          const gchar *hint = active                        ? NULL
                              : dependency->maybe_installed ? C_ ("DownloadSummaryDialog|", "Unticked because a version of this is already installed. Tick it to replace that version.")
                                                            : C_ ("DownloadSummaryDialog|", "Optional dependency. Tick to include it.");
          append_download (dialog, dependency->download, dependency->required_by, active, hint);
        }
      else
        {
          GtkBox *missing = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8));
          gtk_widget_add_css_class (GTK_WIDGET (missing), "error");
          append_label (missing, dependency->name && *dependency->name ? dependency->name : dependency->project_id);
          append_label (missing, C_ ("DownloadSummaryDialog|", "not found"));
          g_autofree gchar *tooltip = format (NC_ ("DownloadSummaryDialog|", "No compatible version of this dependency could be found on either provider. The %1 that needs it may not work."), _ (mesh_content_type_noun (type, FALSE)));
          gtk_widget_set_tooltip_text (GTK_WIDGET (missing), tooltip);
          gtk_box_append (summary->list, GTK_WIDGET (missing));
        }
    }
  update_all (summary);
  g_signal_connect_object (expand, "clicked", G_CALLBACK (toggle_details), dialog, 0);
  g_signal_connect_object (summary->all, "toggled", G_CALLBACK (all_toggled), dialog, 0);
  g_signal_connect_object (summary->toggle_dependencies, "clicked", G_CALLBACK (toggle_dependencies), dialog, 0);
  adw_alert_dialog_choose (dialog, parent, cancel, answer, g_steal_pointer (&task));
}

GPtrArray *
mesh_download_summary_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
