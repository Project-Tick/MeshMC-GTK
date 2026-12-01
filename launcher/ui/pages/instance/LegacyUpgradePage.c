#include "minecraft/legacy/LegacyUpgradeTask.h"
#include "ui/Dialogs.h"
#include "ui/Pages.h"

typedef struct
{
  MeshLegacyInstance *instance;
  MeshInstanceList *list;
  GCancellable *cancel;
  AdwAlertDialog *progress;
  void (*close_page) (GtkWidget *, gpointer);
  gpointer data;
} LegacyPage;

static const gchar *
tr (const gchar *text)
{
  return mesh_tr_context ("LegacyUpgradePage|", text);
}

static LegacyPage *
page_data (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-legacy-upgrade");
}

static void
free_view (gpointer data)
{
  LegacyPage *view = data;
  if (view->cancel)
    g_cancellable_cancel (view->cancel);
  g_clear_object (&view->cancel);
  g_clear_object (&view->progress);
  g_object_unref (view->instance);
  g_object_unref (view->list);
  g_free (view);
}

static gboolean
visible (GtkWidget *page)
{
  return !mesh_instance_is_running (MESH_INSTANCE (page_data (page)->instance));
}

static void
stop (AdwAlertDialog *dialog, const gchar *response, GtkWidget *page)
{
  (void) dialog;
  if (g_str_equal (response, "stop") && page_data (page)->cancel)
    g_cancellable_cancel (page_data (page)->cancel);
}

static void
finished (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  LegacyPage *view = page_data (page);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *id = mesh_instance_list_run_finish (MESH_INSTANCE_LIST (source), result, &error);
  adw_dialog_force_close (ADW_DIALOG (view->progress));
  g_clear_object (&view->progress);
  g_clear_object (&view->cancel);
  gtk_widget_set_sensitive (page, TRUE);
  if (!gtk_widget_get_root (page))
    return;
  if (id && view->close_page)
    view->close_page (page, view->data);
  else if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_custom_message_box_show (page, tr ("Error"), error->message);
}

static void
upgrade (GtkButton *button, GtkWidget *page)
{
  (void) button;
  LegacyPage *view = page_data (page);
  if (view->cancel || !visible (page))
    return;
  MeshInstance *instance = MESH_INSTANCE (view->instance);
  g_autofree gchar *original = mesh_instance_name (instance);
  g_autofree gchar *name = mesh_tr_format ("LegacyUpgradePage|", "%1 (Migrated)", (const gchar *[]){ original, NULL });
  g_autofree gchar *icon = mesh_instance_icon (instance);
  g_autoptr (MeshInstanceTask) task = mesh_legacy_upgrade_task_new (view->instance);
  const MeshInstanceTaskOptions options = { .name = name, .icon = icon, .group = mesh_instance_list_group (view->list, mesh_instance_id (instance)) };
  mesh_instance_task_configure (task, &options);

  view->cancel = g_cancellable_new ();
  view->progress = g_object_ref_sink (ADW_ALERT_DIALOG (adw_alert_dialog_new (tr ("Upgrade the instance"), NULL)));
  GtkWidget *spinner = gtk_spinner_new ();
  gtk_spinner_start (GTK_SPINNER (spinner));
  adw_alert_dialog_set_extra_child (view->progress, spinner);
  adw_alert_dialog_add_response (view->progress, "stop", tr ("Stop"));
  adw_alert_dialog_set_close_response (view->progress, "stop");
  g_signal_connect_object (view->progress, "response", G_CALLBACK (stop), page, 0);
  gtk_widget_set_sensitive (page, FALSE);
  adw_dialog_present (ADW_DIALOG (view->progress), page);
  mesh_instance_list_run_async (view->list, task, view->cancel, finished, g_object_ref (page));
}

MeshPageSpec
mesh_legacy_upgrade_page_new (MeshLegacyInstance *instance, MeshInstanceList *list, void (*close_page) (GtkWidget *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *button = gtk_button_new_with_label (tr ("Upgrade the instance"));
  gtk_widget_set_halign (button, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (page), button);
  LegacyPage *view = g_new0 (LegacyPage, 1);
  view->instance = g_object_ref (instance);
  view->list = g_object_ref (list);
  view->close_page = close_page;
  view->data = data;
  g_object_set_data_full (G_OBJECT (page), "mesh-legacy-upgrade", view, free_view);
  g_signal_connect_object (button, "clicked", G_CALLBACK (upgrade), page, 0);
  return (MeshPageSpec){ .id = "upgrade", .title = tr ("Upgrade"), .help = "Legacy-upgrade", .should_display = visible, .content = page };
}
