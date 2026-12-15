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
#include "mesh-download.h"
#include "mesh-java-download-task.h"
#include "mesh-java-utils.h"
#include "mesh-theme.h"

typedef struct _JavaInstallTask
{
  MeshTask parent;
  SoupSession *session;
  MeshJavaRuntime *runtime;
  gchar *directory;
  gchar *executable;
} JavaInstallTask;
typedef MeshTaskClass JavaInstallTaskClass;

G_DEFINE_TYPE (JavaInstallTask, java_install_task, MESH_TYPE_TASK)

static void
java_install_task_finalize (GObject *object)
{
  JavaInstallTask *task = (JavaInstallTask *) object;
  g_clear_object (&task->session);
  mesh_java_runtime_free (task->runtime);
  g_free (task->directory);
  g_free (task->executable);
  G_OBJECT_CLASS (java_install_task_parent_class)->finalize (object);
}

static void
download_progress (MeshJavaDownloadStage stage, guint index, MeshNetPartState state, guint64 received, gint64 total, gpointer data)
{
  (void) index;
  (void) state;
  MeshTask *task = data;
  const gchar *statuses[] = { NC_ ("JavaDownloadDialog|", "Loading runtime details..."), NC_ ("JavaDownloadDialog|", "Downloading Java..."), NC_ ("JavaDownloadDialog|", "Downloading Java..."), NC_ ("JavaDownloadDialog|", "Installing Java...") };
  mesh_task_set_status (task, g_dpgettext2 (GETTEXT_PACKAGE, "JavaDownloadDialog|", statuses[stage]));
  mesh_task_set_progress (task, (gint64) MIN (received, (guint64) G_MAXINT64), total);
}

static void
java_installed (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (MeshTask) base = data;
  JavaInstallTask *task = (JavaInstallTask *) base;
  g_autoptr (GError) error = NULL;
  task->executable = mesh_java_download_finish (result, &error);
  if (task->executable)
    mesh_task_succeed (base);
  else
    mesh_task_fail (base, error);
}

static void
java_install_task_execute (MeshTask *base)
{
  JavaInstallTask *task = (JavaInstallTask *) base;
  mesh_java_download_async (task->session, task->runtime, task->directory, mesh_task_cancellable (base),
                            download_progress, base, java_installed, g_object_ref (base));
}

static gboolean
java_install_task_abort (MeshTask *task)
{
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
java_install_task_class_init (JavaInstallTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = java_install_task_finalize;
  klass->execute = java_install_task_execute;
  klass->abort = java_install_task_abort;
}

static void
java_install_task_init (JavaInstallTask *task)
{
  (void) task;
}

typedef enum
{
  ADOPTIUM,
  SEMERU,
  ZULU,
  MOJANG,
} JavaSource;

typedef struct
{
  JavaSource source;
  const gchar *name, *icon;
} JavaProvider;

typedef struct
{
  const gchar *runtime, *os, *arch, *zulu_suffix, *mojang;
} JavaPlatform;

static const JavaPlatform platforms[] = {
  { "linux-x64", "linux", "x64", "-linux_x64.zip", "linux" },
  { "linux-arm64", "linux", "aarch64", "-linux_aarch64.tar.gz", NULL },
  { "linux-riscv64", "linux", "riscv64", NULL, NULL },
  { "mac-os-x64", "mac", "x64", "-macosx_x64.zip", "mac-os" },
  { "mac-os-arm64", "mac", "aarch64", "-macosx_aarch64.zip", "mac-os-arm64" },
};

typedef struct
{
  SoupSession *session;
  gchar *directory;
  GtkListBox *providers;
  GtkListBox *versions;
  GtkListBox *builds;
  GtkLabel *info;
  GtkWidget *download;
  GCancellable *request;
  GPtrArray *runtime_list;
  GTask *completion;
  gboolean installing;
  JavaSource source;
  const JavaPlatform *platform;
  GPtrArray *catalog;
} JavaDownloadDialog;

typedef struct
{
  GWeakRef window;
  GCancellable *cancel;
  JavaSource source;
  const JavaPlatform *platform;
  gint major;
  guint page;
  GPtrArray *builds;
} DetailsRequest;

typedef struct
{
  MeshTask *task;
  GWeakRef window;
} InstallRequest;

static JavaDownloadDialog *
view_of (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-java-download");
}

static void
cancel_fetch (JavaDownloadDialog *view)
{
  if (view->request)
    g_cancellable_cancel (view->request);
  g_clear_object (&view->request);
}

static void
view_free (gpointer data)
{
  JavaDownloadDialog *view = data;
  cancel_fetch (view);
  if (view->completion)
    {
      g_task_return_pointer (view->completion, NULL, NULL);
      g_object_unref (view->completion);
    }
  g_clear_pointer (&view->runtime_list, g_ptr_array_unref);
  g_clear_pointer (&view->catalog, g_ptr_array_unref);
  g_object_unref (view->session);
  g_free (view->directory);
  g_free (view);
}

static void
clear_rows (GtkListBox *list)
{
  GtkWidget *row;
  while ((row = gtk_widget_get_first_child (GTK_WIDGET (list))))
    gtk_list_box_remove (list, row);
}

static GtkWidget *
append_row (GtkListBox *list, const gchar *name, const gchar *icon, gpointer item)
{
  GtkWidget *row = gtk_list_box_row_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  if (icon)
    {
      g_autoptr (GIcon) asset = mesh_theme_manager_icon (NULL, icon);
      GtkWidget *image = asset ? gtk_image_new_from_gicon (asset) : gtk_image_new_from_icon_name ("application-x-executable-symbolic");
      gtk_image_set_pixel_size (GTK_IMAGE (image), 24);
      gtk_box_append (GTK_BOX (box), image);
    }
  GtkWidget *label = gtk_label_new (name);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_box_append (GTK_BOX (box), label);
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), box);
  g_object_set_data (G_OBJECT (row), "mesh-java-runtime", item);
  gtk_list_box_append (list, row);
  return row;
}

static void
info (JavaDownloadDialog *view, const gchar *message, const gchar *value)
{
  g_autofree gchar *formatted = mesh_format (g_dpgettext2 (GETTEXT_PACKAGE, "JavaDownloadDialog|", message), (const gchar *const[]){ value, NULL });
  gtk_label_set_text (view->info, formatted);
}

static void
build_selected (GtkListBox *list, GtkListBoxRow *row, GtkWindow *window)
{
  (void) list;
  JavaDownloadDialog *view = view_of (window);
  MeshJavaRuntime *runtime = row ? g_object_get_data (G_OBJECT (row), "mesh-java-runtime") : NULL;
  gtk_widget_set_sensitive (view->download, runtime && !view->installing);
  if (runtime)
    {
      g_autofree gchar *version = mesh_java_runtime_format_version (&runtime->version);
      g_autofree gchar *hash = runtime->checksum_hash && *runtime->checksum_hash
                                   ? mesh_format (C_ ("JavaDownloadDialog|", "Yes (%1)"), (const gchar *const[]){ runtime->checksum_type, NULL })
                                   : NULL;
      const gchar *args[] = { runtime->name, version, runtime->runtime_os, hash ? hash : C_ ("JavaDownloadDialog|", "None"), NULL };
      g_autofree gchar *text = mesh_format (C_ ("JavaDownloadDialog|", "Ready to download: %1\nVersion: %2\nPlatform: %3\nChecksum: %4"), args);
      gtk_label_set_text (view->info, text);
    }
}

enum
{
  JAVA_RELEASE_PAGE_SIZE = 20,
  JAVA_RELEASE_MAX_PAGES = 10
};

static void start_details (JavaDownloadDialog *view, DetailsRequest *request);

static void
details_request_free (DetailsRequest *request)
{
  g_weak_ref_clear (&request->window);
  g_object_unref (request->cancel);
  g_clear_pointer (&request->builds, g_ptr_array_unref);
  g_free (request);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (DetailsRequest, details_request_free)

static void
show_builds (JavaDownloadDialog *view, GPtrArray *items)
{
  view->runtime_list = items;
  const gchar *platform = mesh_java_runtime_os ();
  for (guint i = 0; i < items->len; ++i)
    {
      MeshJavaRuntime *runtime = items->pdata[i];
      if (g_strcmp0 (runtime->runtime_os, platform) == 0)
        {
          g_autofree gchar *text = mesh_java_runtime_format_version (&runtime->version);
          append_row (view->builds, text, NULL, runtime);
        }
    }
  GtkListBoxRow *first = gtk_list_box_get_row_at_index (view->builds, 0);
  if (first)
    gtk_list_box_select_row (view->builds, first);
  else
    info (view, NC_ ("JavaDownloadDialog|", "No builds available for your platform (%1)."), platform);
}

static void
show_versions (JavaDownloadDialog *view, const GArray *versions)
{
  for (guint i = 0; i < versions->len; ++i)
    {
      gint major = g_array_index (versions, gint, i);
      g_autofree gchar *name = g_strdup_printf ("Java %d", major);
      append_row (view->versions, name, NULL, GINT_TO_POINTER (major));
    }
  gtk_label_set_text (view->info, versions->len ? C_ ("JavaDownloadDialog|", "Select a version.") : C_ ("JavaDownloadDialog|", "No versions available for this provider."));
}

static void
details_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (DetailsRequest) request = data;
  g_autoptr (GtkWindow) window = g_weak_ref_get (&request->window);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  JavaDownloadDialog *view = window ? view_of (window) : NULL;
  if (!view || view->request != request->cancel || g_cancellable_is_cancelled (request->cancel))
    return;

  g_autoptr (JsonNode) root = response ? mesh_json_parse (response->body, TRUE, &error) : NULL;
  if (request->major)
    {
      JsonArray *releases = root ? mesh_json_require_array (root, "Java releases", &error) : NULL;
      if (releases)
        {
          GPtrArray *page = mesh_java_runtime_parse_release_builds (releases, request->major, request->platform->os,
                                                                    request->platform->arch, request->source == SEMERU);
          if (request->builds)
            g_ptr_array_extend_and_steal (request->builds, page);
          else
            request->builds = page;
          if (json_array_get_length (releases) == JAVA_RELEASE_PAGE_SIZE && ++request->page < JAVA_RELEASE_MAX_PAGES)
            {
              start_details (view, g_steal_pointer (&request));
              return;
            }
        }
      g_clear_object (&view->request);
      if (releases || g_error_matches (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
        {
          if (request->builds)
            show_builds (view, g_steal_pointer (&request->builds));
          else
            info (view, NC_ ("JavaDownloadDialog|", "No builds available for your platform (%1)."), request->platform->runtime);
        }
      else
        info (view, NC_ ("JavaDownloadDialog|", "Failed to load runtime details: %1"), error->message);
      return;
    }

  g_clear_object (&view->request);
  g_autoptr (GArray) versions = NULL;
  if (root && request->source == MOJANG)
    view->catalog = mesh_java_runtime_parse_mojang (root, request->platform->mojang, &error);
  else if (root && request->source == ZULU)
    view->catalog = mesh_java_runtime_parse_zulu (root, request->platform->zulu_suffix, &error);
  else if (root)
    versions = mesh_java_runtime_parse_release_index (root, &error);
  if (view->catalog)
    versions = mesh_java_runtime_index_from_builds (view->catalog);
  if (versions)
    show_versions (view, versions);
  else
    info (view, NC_ ("JavaDownloadDialog|", "Failed to load versions: %1"), error->message);
}

static void
start_details (JavaDownloadDialog *view, DetailsRequest *request)
{
  g_autofree gchar *uri = NULL;
  switch (request->source)
    {
    case MOJANG:
      uri = g_strdup ("https://piston-meta.mojang.com/v1/products/java-runtime/2ec0cc96c44e5a76b9c8b7c39df7210883d12871/all.json");
      break;
    case ZULU:
      uri = g_strdup_printf ("https://api.azul.com/metadata/v1/zulu/packages/?os=%s&arch=%s&archive_type=%s"
                             "&java_package_type=jre&availability_types=CA&release_status=ga&javafx_bundled=false"
                             "&crac_supported=false&latest=true&page=1&page_size=100&include_fields=sha256_hash",
                             g_str_equal (request->platform->os, "mac") ? "macos" : "linux-glibc",
                             request->platform->arch, g_str_has_suffix (request->platform->zulu_suffix, ".zip") ? "zip" : "tar.gz");
      break;
    case ADOPTIUM:
    case SEMERU:
      {
        const gboolean openj9 = request->source == SEMERU;
        const gchar *base = openj9 ? "https://api.adoptopenjdk.net" : "https://api.adoptium.net";
        if (!request->major)
          uri = g_strconcat (base, "/v3/info/available_releases", NULL);
        else
          uri = g_strdup_printf ("%s/v3/assets/feature_releases/%d/ga?os=%s&architecture=%s"
                                 "&image_type=jre&jvm_impl=%s&heap_size=normal&vendor=%s&page_size=%d&page=%u&sort_order=DESC",
                                 base, request->major, request->platform->os, request->platform->arch,
                                 openj9 ? "openj9" : "hotspot", openj9 ? "ibm" : "eclipse", JAVA_RELEASE_PAGE_SIZE, request->page);
        break;
      }
    }

  const MeshDownloadOptions options = {
    .uri = uri,
    .validation = { .has_maximum_size = TRUE, .maximum_size = 8 * 1024 * 1024 },
    .stall_timeout_ms = 15000,
  };
  g_autoptr (MeshNetAction) action = mesh_download_new (view->session, &options);
  mesh_net_action_run_async (action, request->cancel, NULL, NULL, details_finished, request);
}

static void
fetch (GtkWindow *window, gint major)
{
  JavaDownloadDialog *view = view_of (window);
  cancel_fetch (view);
  view->request = g_cancellable_new ();
  DetailsRequest *request = g_new0 (DetailsRequest, 1);
  g_weak_ref_init (&request->window, window);
  request->cancel = g_object_ref (view->request);
  request->source = view->source;
  request->platform = view->platform;
  request->major = major;
  start_details (view, request);
}

static void
version_selected (GtkListBox *list, GtkListBoxRow *row, GtkWindow *window)
{
  (void) list;
  if (!row)
    return;
  JavaDownloadDialog *view = view_of (window);
  gint major = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (row), "mesh-java-runtime"));
  clear_rows (view->builds);
  g_clear_pointer (&view->runtime_list, g_ptr_array_unref);
  gtk_widget_set_sensitive (view->download, FALSE);
  if (view->catalog)
    {
      GPtrArray *builds = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_java_runtime_free);
      for (guint i = 0; i < view->catalog->len; ++i)
        {
          MeshJavaRuntime *runtime = view->catalog->pdata[i];
          if (runtime->version.major == major)
            g_ptr_array_add (builds, mesh_java_runtime_copy (runtime));
        }
      show_builds (view, builds);
      return;
    }
  g_autofree gchar *name = g_strdup_printf ("Java %d", major);
  info (view, NC_ ("JavaDownloadDialog|", "Loading builds for %1..."), name);
  fetch (window, major);
}

static void
provider_selected (GtkListBox *list, GtkListBoxRow *row, GtkWindow *window)
{
  (void) list;
  if (!row)
    return;
  JavaDownloadDialog *view = view_of (window);
  cancel_fetch (view);
  const JavaProvider *provider = g_object_get_data (G_OBJECT (row), "mesh-java-runtime");
  clear_rows (view->versions);
  clear_rows (view->builds);
  g_clear_pointer (&view->runtime_list, g_ptr_array_unref);
  g_clear_pointer (&view->catalog, g_ptr_array_unref);
  gtk_widget_set_sensitive (view->download, FALSE);
  view->source = provider->source;
  if (!view->platform ||
      (view->source == ZULU && !view->platform->zulu_suffix) ||
      (view->source == MOJANG && !view->platform->mojang))
    {
      info (view, NC_ ("JavaDownloadDialog|", "No builds available for your platform (%1)."), mesh_java_runtime_os ());
      return;
    }
  info (view, NC_ ("JavaDownloadDialog|", "Loading versions for %1..."), provider->name);
  fetch (window, 0);
}

static void
install_free (InstallRequest *request)
{
  g_weak_ref_clear (&request->window);
  g_object_unref (request->task);
  g_free (request);
}

static void
install_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  InstallRequest *request = data;
  g_autoptr (GtkWindow) window = g_weak_ref_get (&request->window);
  g_autoptr (GError) error = NULL;
  gboolean ok = mesh_progress_dialog_run_finish (result, &error);
  if (window)
    {
      JavaDownloadDialog *view = view_of (window);
      view->installing = FALSE;
      if (ok && view->completion)
        {
          g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
          JavaInstallTask *task = (JavaInstallTask *) request->task;
          cancel_fetch (view);
          /* The progress dialog can still be animating out and intercept a close request. */
          gtk_window_destroy (window);
          g_task_return_pointer (completion, g_strdup (task->executable), g_free);
        }
      else
        {
          build_selected (view->builds, gtk_list_box_get_selected_row (view->builds), window);
          if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
            mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("JavaDownloadDialog|", "Java Download Failed"), error->message);
        }
    }
  install_free (request);
}

static void
start_install (GtkWindow *window, InstallRequest *request)
{
  JavaDownloadDialog *view = view_of (window);
  view->installing = TRUE;
  gtk_widget_set_sensitive (view->download, FALSE);
  mesh_progress_dialog_run_async (GTK_WIDGET (window), request->task, C_ ("JavaDownloadDialog|", "Stop"), NULL, install_finished, request);
}

static void
reinstall_answer (GObject *source, GAsyncResult *result, gpointer data)
{
  InstallRequest *request = data;
  g_autoptr (GtkWindow) window = g_weak_ref_get (&request->window);
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (window && g_strcmp0 (response, "yes") == 0)
    start_install (window, request);
  else
    install_free (request);
}

static void
download (GtkButton *button, GtkWindow *window)
{
  (void) button;
  JavaDownloadDialog *view = view_of (window);
  GtkListBoxRow *row = gtk_list_box_get_selected_row (view->builds);
  MeshJavaRuntime *runtime = row ? g_object_get_data (G_OBJECT (row), "mesh-java-runtime") : NULL;
  if (!runtime || view->installing)
    return;
  const gchar *pattern = "^[A-Za-z0-9][A-Za-z0-9._+-]*$";
  if (!runtime->vendor || !runtime->name || !g_regex_match_simple (pattern, runtime->vendor, 0, 0) || !g_regex_match_simple (pattern, runtime->name, 0, 0))
    {
      mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("JavaDownloadDialog|", "Java Download"), C_ ("JavaDownloadDialog|", "Invalid Java runtime name or vendor."));
      return;
    }
  g_autofree gchar *version = mesh_java_runtime_format_version (&runtime->version);
  g_autofree gchar *folder = g_strconcat (runtime->name, "-", version, NULL);
  JavaInstallTask *task = g_object_new (java_install_task_get_type (), NULL);
  task->session = g_object_ref (view->session);
  task->runtime = mesh_java_runtime_copy (runtime);
  task->directory = g_build_filename (view->directory, runtime->vendor, folder, NULL);
  InstallRequest *request = g_new0 (InstallRequest, 1);
  request->task = MESH_TASK (task);
  g_weak_ref_init (&request->window, window);
  if (!g_file_test (task->directory, G_FILE_TEST_EXISTS))
    {
      start_install (window, request);
      return;
    }
  g_autofree gchar *body = mesh_format (C_ ("JavaDownloadDialog|", "Reinstall the Java runtime at %1?"), (const gchar *const[]){ task->directory, NULL });
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("JavaDownloadDialog|", "Already Installed"), body));
  adw_alert_dialog_add_responses (dialog, "no", _ ("No"), "yes", _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (dialog, "no");
  adw_alert_dialog_set_default_response (dialog, "no");
  adw_alert_dialog_choose (dialog, GTK_WIDGET (window), NULL, reinstall_answer, request);
}

static gboolean
close_requested (GtkWindow *window, gpointer data)
{
  (void) data;
  JavaDownloadDialog *view = view_of (window);
  if (view->installing)
    return TRUE;
  cancel_fetch (view);
  g_autoptr (GTask) completion = g_steal_pointer (&view->completion);
  if (completion)
    g_task_return_pointer (completion, NULL, NULL);
  return FALSE;
}

static GtkListBox *
column (GtkBox *columns, const gchar *title)
{
  GtkWidget *frame = gtk_frame_new (title);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  GtkListBox *list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_widget_set_hexpand (frame, TRUE);
  gtk_widget_set_vexpand (frame, TRUE);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (list));
  gtk_frame_set_child (GTK_FRAME (frame), scroll);
  gtk_box_append (columns, frame);
  return list;
}

void
mesh_java_download_dialog_choose (GtkWindow *parent, SoupSession *session, MeshSettings *settings, GAsyncReadyCallback callback, gpointer data)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_title (window, C_ ("JavaDownloadDialog|", "Download Java"));
  gtk_window_set_default_size (window, 800, 500);
  JavaDownloadDialog *view = g_new0 (JavaDownloadDialog, 1);
  view->session = g_object_ref (session);
  view->directory = mesh_java_managed_root (settings);
  view->completion = g_task_new (NULL, NULL, callback, data);
  g_object_set_data_full (G_OBJECT (window), "mesh-java-download", view, view_free);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  gtk_widget_set_margin_start (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_end (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_top (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_bottom (GTK_WIDGET (box), 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (box));
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  GtkBox *columns = GTK_BOX (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8));
  gtk_box_set_homogeneous (columns, TRUE);
  view->providers = column (columns, C_ ("JavaDownloadDialog|", "Provider"));
  view->versions = column (columns, C_ ("JavaDownloadDialog|", "Version"));
  view->builds = column (columns, C_ ("JavaDownloadDialog|", "Build"));
  gtk_widget_set_vexpand (GTK_WIDGET (columns), TRUE);
  gtk_box_append (box, GTK_WIDGET (columns));

  view->info = GTK_LABEL (gtk_label_new (C_ ("JavaDownloadDialog|", "Select a Java provider, version, and build to download.")));
  gtk_widget_set_name (GTK_WIDGET (view->info), "java-download-status");
  gtk_label_set_xalign (view->info, 0.0f);
  gtk_label_set_wrap (view->info, TRUE);
  gtk_box_append (box, GTK_WIDGET (view->info));
  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (buttons, GTK_ALIGN_END);
  GtkWidget *cancel = gtk_button_new_with_label (C_ ("JavaDownloadDialog|", "Cancel"));
  view->download = gtk_button_new_with_label (C_ ("JavaDownloadDialog|", "Download"));
  gtk_widget_add_css_class (view->download, "suggested-action");
  gtk_widget_set_sensitive (view->download, FALSE);
  gtk_box_append (GTK_BOX (buttons), cancel);
  gtk_box_append (GTK_BOX (buttons), view->download);
  gtk_box_append (box, buttons);

  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), NULL);
  g_signal_connect_object (cancel, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (view->download, "clicked", G_CALLBACK (download), window, 0);
  g_signal_connect_object (view->providers, "row-selected", G_CALLBACK (provider_selected), window, 0);
  g_signal_connect_object (view->versions, "row-selected", G_CALLBACK (version_selected), window, 0);
  g_signal_connect_object (view->builds, "row-selected", G_CALLBACK (build_selected), window, 0);
  const gchar *platform = mesh_java_runtime_os ();
  for (guint i = 0; i < G_N_ELEMENTS (platforms); ++i)
    if (g_str_equal (platform, platforms[i].runtime))
      {
        view->platform = &platforms[i];
        break;
      }
  static const JavaProvider providers[] = {
    { ADOPTIUM, "Eclipse Adoptium", "adoptium" },
    { ZULU, "Azul Zulu", "azul" },
    { SEMERU, "IBM Semeru (OpenJ9)", "openj9_hex_custom" },
    { MOJANG, "Mojang", "mojang" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (providers); ++i)
    append_row (view->providers, providers[i].name, providers[i].icon, (gpointer) &providers[i]);
  gtk_list_box_select_row (view->providers, gtk_list_box_get_row_at_index (view->providers, 0));
  gtk_window_present (window);
}

gchar *
mesh_java_download_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
