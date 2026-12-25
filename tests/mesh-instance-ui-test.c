#include <epoxy/gl.h>
#include <glib/gstdio.h>
#include <libsoup/soup.h>

#include "mesh-config.h"
#include "mesh-desktop-integration.h"
#include "mesh-dialogs.h"
#include "mesh-file-system.h"
#include "mesh-gzip.h"
#include "mesh-icon-engine.h"
#include "mesh-instance-import-task.h"
#include "mesh-instance-shortcuts.h"
#include "mesh-java-common.h"
#include "mesh-java-runtime.h"
#include "mesh-java-utils.h"
#include "mesh-launcher-runtime.h"
#include "mesh-minecraft-instance.h"
#include "mesh-modrinth-content-model.h"
#include "mesh-pack-browser-page.h"
#include "mesh-pages.h"
#include "mesh-quick-play-target.h"
#include "mesh-skin-widget.h"
#include "mesh-theme.h"
#include "mesh-ui.h"
#include "mesh-widgets.h"
#include "mesh-windows.h"
#include "mesh-zip.h"
#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#endif
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#endif
#ifdef GDK_WINDOWING_MACOS
#include <gdk/macos/gdkmacos.h>
#include <objc/message.h>
#endif
#ifdef MESH_MODPLATFORM_HTTP
#include "mesh-atl-pages.h"
#include <webp/encode.h>
#endif

static gboolean display_available;

#if defined(GDK_WINDOWING_X11) || defined(GDK_WINDOWING_WAYLAND)
static GLogWriterOutput
display_test_log_writer (GLogLevelFlags level, const GLogField *fields, gsize n_fields, gpointer data)
{
  if ((level & G_LOG_LEVEL_MASK) == G_LOG_LEVEL_WARNING)
    {
      const gchar *domain = NULL;
      const gchar *message = NULL;
      for (gsize i = 0; i < n_fields; ++i)
        {
          if (fields[i].length != -1)
            continue;
          if (g_str_equal (fields[i].key, "GLIB_DOMAIN"))
            domain = fields[i].value;
          else if (g_str_equal (fields[i].key, "MESSAGE"))
            message = fields[i].value;
        }
      if (g_strcmp0 (domain, "Gdk") == 0 &&
          (g_strcmp0 (message, "gdk_frame_timings_submitted() called on submitted frame.") == 0 ||
           g_strcmp0 (message, "gdk_frame_timings_presented() called on already presented frame.") == 0 ||
           g_str_has_prefix (message, "Duplicate call to gdk_frame_timings_presented()")))
        return g_log_writer_standard_streams (level & ~G_LOG_FLAG_FATAL, fields, n_fields, data);
    }
  return g_log_writer_default (level, fields, n_fields, data);
}
#endif

static void
put (const gchar *root, const gchar *relative, const gchar *text)
{
  g_autofree gchar *path = g_build_filename (root, relative, NULL);
  g_autoptr (GBytes) bytes = g_bytes_new_static (text, strlen (text));
  g_assert_true (mesh_fs_write (path, bytes, NULL));
}

static MeshInstanceList *
instances_new (const gchar *root)
{
  g_autofree gchar *instances = g_build_filename (root, "instances", NULL);
  g_autofree gchar *groups = g_build_filename (root, "groups.json", NULL);
  MeshInstanceProvider provider = mesh_minecraft_instance_provider (root, NULL);
  g_autoptr (GError) error = NULL;
  MeshInstanceList *list = mesh_instance_list_new (NULL, instances, groups, &provider, &error);
  g_assert_no_error (error);
  return list;
}

static GtkWidget *
find_widget (GtkWidget *root, GType type, const gchar *name)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (root, type) && (!name || g_strcmp0 (gtk_widget_get_name (root), name) == 0))
    return root;
  for (GtkWidget *child = gtk_widget_get_first_child (root); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *found = find_widget (child, type, name);
      if (found)
        return found;
    }
  return NULL;
}

static GtkWidget *
find_button (GtkWidget *root, const gchar *label)
{
  if (GTK_IS_BUTTON (root) && g_strcmp0 (gtk_button_get_label (GTK_BUTTON (root)), label) == 0)
    return root;
  for (GtkWidget *child = gtk_widget_get_first_child (root); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *found = find_button (child, label);
      if (found)
        return found;
    }
  return NULL;
}

static void
iterate (void)
{
  while (g_main_context_iteration (NULL, FALSE))
    {
    }
}

static void
settle_window_layout (void)
{
  gint64 until = g_get_monotonic_time () + 250 * G_TIME_SPAN_MILLISECOND;
  while (g_get_monotonic_time () < until)
    {
      iterate ();
      g_usleep (1000);
    }
}

#ifndef GDK_WINDOWING_MACOS
static GtkWidget *
find_titlebar_close (GtkWidget *widget)
{
  if (!gtk_widget_get_mapped (widget))
    return NULL;
  if (GTK_IS_BUTTON (widget) && gtk_widget_has_css_class (widget, "close") &&
      gtk_widget_get_ancestor (widget, GTK_TYPE_WINDOW_CONTROLS))
    return widget;
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *button = find_titlebar_close (child);
      if (button)
        return button;
    }
  return NULL;
}
#endif

static void
activate_titlebar_close (GtkWindow *window)
{
  g_autoptr (GtkWindow) hold = g_object_ref (window);
#ifdef GDK_WINDOWING_MACOS
  GdkSurface *surface = gtk_native_get_surface (GTK_NATIVE (window));
  g_assert_true (GDK_IS_MACOS_SURFACE (surface));
  id native = gdk_macos_surface_get_native_window (GDK_MACOS_SURFACE (surface));
  g_assert_nonnull (native);
  void (*perform_close) (id, SEL, id) = (void (*) (id, SEL, id)) objc_msgSend;
  perform_close (native, sel_registerName ("performClose:"), nil);
#else
  GtkWidget *button = find_titlebar_close (GTK_WIDGET (window));
  g_assert_nonnull (button);
  g_assert_true (gtk_widget_is_sensitive (button));
  GtkWidget *target = NULL;
  gint64 deadline = g_get_monotonic_time () + 2 * G_USEC_PER_SEC;
  do
    {
      graphene_rect_t bounds;
      g_assert_true (gtk_widget_compute_bounds (button, GTK_WIDGET (window), &bounds));
      target = gtk_widget_pick (GTK_WIDGET (window), bounds.origin.x + bounds.size.width / 2,
                                bounds.origin.y + bounds.size.height / 2, GTK_PICK_DEFAULT);
      if (target == button || (target && gtk_widget_is_ancestor (target, button)))
        break;
      iterate ();
      g_usleep (10000);
    }
  while (g_get_monotonic_time () < deadline);
  g_assert_true (target == button || (target && gtk_widget_is_ancestor (target, button)));
  g_signal_emit_by_name (button, "clicked");
#endif
  settle_window_layout ();
  g_assert_false (gtk_widget_get_visible (GTK_WIDGET (window)));
}

static gboolean
requires_display (gboolean mapped)
{
  if (!display_available)
    {
      g_test_skip ("GTK display unavailable");
      return FALSE;
    }
#ifdef __APPLE__
  if (mapped && !g_getenv ("MESHMC_TEST_PRESENT_WINDOWS"))
    {
      g_test_skip ("Set MESHMC_TEST_PRESENT_WINDOWS=1 in a macOS desktop session to present native test windows");
      return FALSE;
    }
#else
  (void) mapped;
#endif
  return TRUE;
}

static void
dialog_opening_selection (void)
{
  if (!requires_display (TRUE))
    return;
  GtkWindow *parent = GTK_WINDOW (adw_window_new ());
  gtk_window_present (parent);

  mesh_offline_name_dialog_choose (GTK_WIDGET (parent), "ExamplePlayer", NULL, NULL, NULL);
  settle_window_layout ();
  AdwDialog *dialog = adw_window_get_visible_dialog (ADW_WINDOW (parent));
  g_assert_true (ADW_IS_ALERT_DIALOG (dialog));
  GtkWidget *entry = adw_alert_dialog_get_extra_child (ADW_ALERT_DIALOG (dialog));
  GtkWidget *focus = adw_dialog_get_focus (dialog);
  g_assert_nonnull (focus);
  g_assert_true (focus == entry || gtk_widget_is_ancestor (focus, entry));
  g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "ExamplePlayer");
  g_assert_false (gtk_editable_get_selection_bounds (GTK_EDITABLE (entry), NULL, NULL));
  gtk_editable_select_region (GTK_EDITABLE (entry), 0, -1);
  gint start, end;
  g_assert_true (gtk_editable_get_selection_bounds (GTK_EDITABLE (entry), &start, &end));
  g_assert_cmpint (start, ==, 0);
  g_assert_cmpint (end, ==, 13);
  g_assert_true (adw_dialog_close (dialog));
  settle_window_layout ();

  g_assert_false (mesh_java_check_jvm_args ("-Xmx2G", parent));
  settle_window_layout ();
  g_autoptr (GListModel) windows = g_object_ref (gtk_window_get_toplevels ());
  g_autoptr (GtkWindow) warning = NULL;
  for (guint i = 0; i < g_list_model_get_n_items (windows); ++i)
    {
      g_autoptr (GtkWindow) candidate = g_list_model_get_item (windows, i);
      if (gtk_window_get_transient_for (candidate) == parent)
        {
          warning = g_steal_pointer (&candidate);
          break;
        }
    }
  g_assert_nonnull (warning);
  GtkLabel *message = GTK_LABEL (find_widget (gtk_window_get_child (warning), GTK_TYPE_LABEL, NULL));
  g_assert_true (gtk_label_get_selectable (message));
  g_assert_false (gtk_label_get_selection_bounds (message, NULL, NULL));
  gtk_label_select_region (message, 0, -1);
  g_assert_true (gtk_label_get_selection_bounds (message, NULL, NULL));
  g_assert_true (GTK_IS_BUTTON (gtk_window_get_focus (warning)));
  gtk_window_destroy (warning);
  gtk_window_destroy (parent);
}

static void
route_local_request (SoupSession *session, SoupMessage *message, GUri *server)
{
  (void) session;
  GUri *original = soup_message_get_uri (message);
  g_autoptr (GUri) local = g_uri_build (G_URI_FLAGS_ENCODED, g_uri_get_scheme (server), NULL, g_uri_get_host (server),
                                        g_uri_get_port (server), g_uri_get_path (original), g_uri_get_query (original), NULL);
  soup_message_set_uri (message, local);
}

typedef enum
{
  JAVA_FIXTURE_UNAVAILABLE,
  JAVA_FIXTURE_ADOPTIUM,
  JAVA_FIXTURE_ZULU,
  JAVA_FIXTURE_SEMERU,
  JAVA_FIXTURE_MOJANG,
  JAVA_FIXTURE_MOJANG_EMPTY,
} JavaFixtureProvider;

typedef struct
{
  GBytes *archive;
  gchar *checksum;
  guint pages;
  JavaFixtureProvider provider;
  gchar *manifest;
} JavaDialogFixture;

static void
java_dialog_response (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  JavaDialogFixture *fixture = data;
  const gchar *body;
  g_autofree gchar *payload = NULL;
  if (g_str_equal (path, "/v3/info/available_releases"))
    {
      if (fixture->provider == JAVA_FIXTURE_UNAVAILABLE)
        {
          soup_server_message_set_status (message, SOUP_STATUS_SERVICE_UNAVAILABLE, NULL);
          return;
        }
      body = "{\"available_releases\":[21]}";
    }
  else if ((fixture->provider != JAVA_FIXTURE_UNAVAILABLE) && g_str_equal (path, "/v3/assets/feature_releases/21/ga"))
    {
      const gchar *platform = mesh_java_runtime_os ();
      const gchar *os = g_str_has_prefix (platform, "mac-os") ? "mac" : "linux";
      const gchar *arch = g_str_has_suffix (platform, "arm64") ? "aarch64" : g_str_has_suffix (platform, "riscv64") ? "riscv64"
                                                                                                                    : "x64";
      g_assert_cmpstr (g_hash_table_lookup (query, "architecture"), ==, arch);
      g_assert_cmpstr (g_hash_table_lookup (query, "os"), ==, os);
      g_assert_cmpstr (g_hash_table_lookup (query, "image_type"), ==, "jre");
      const gboolean openj9 = fixture->provider == JAVA_FIXTURE_SEMERU;
      g_assert_cmpstr (g_hash_table_lookup (query, "vendor"), ==, openj9 ? "ibm" : "eclipse");
      g_assert_cmpstr (g_hash_table_lookup (query, "jvm_impl"), ==, openj9 ? "openj9" : "hotspot");
      g_autofree gchar *page = g_strdup_printf ("%u", fixture->pages);
      g_assert_cmpstr (g_hash_table_lookup (query, "page"), ==, page);
      gboolean first = fixture->pages++ == 0;
      g_autoptr (GString) releases = g_string_new ("[");
      g_string_append_printf (releases, "{\"version_data\":{\"major\":21,\"security\":%d,\"patch\":1,\"build\":2},"
                                        "\"binaries\":[{\"os\":\"%s\",\"architecture\":\"%s\",\"image_type\":\"jre\","
                                        "\"package\":{\"link\":\"https://example.test/runtime.zip\",\"checksum\":\"%s\"}}]}",
                              first ? 14 : 13, os, arch, fixture->checksum);
      if (first)
        for (guint i = 1; i < 20; ++i)
          g_string_append (releases, ",{}");
      g_string_append_c (releases, ']');
      payload = g_string_free_and_steal (g_steal_pointer (&releases));
      body = payload;
    }
  else if (fixture->provider == JAVA_FIXTURE_ZULU && g_str_equal (path, "/metadata/v1/zulu/packages/"))
    {
      const gchar *platform = mesh_java_runtime_os ();
      const gchar *suffix = g_str_equal (platform, "linux-arm64")    ? "-linux_aarch64.tar.gz"
                            : g_str_equal (platform, "mac-os-arm64") ? "-macosx_aarch64.zip"
                            : g_str_equal (platform, "mac-os-x64")   ? "-macosx_x64.zip"
                                                                     : "-linux_x64.zip";
      g_assert_cmpstr (g_hash_table_lookup (query, "include_fields"), ==, "sha256_hash");
      payload = g_strdup_printf ("[{\"java_version\":[21,0,13,2],\"download_url\":\"https://example.test/runtime%s\","
                                 "\"sha256_hash\":\"%s\"}]",
                                 suffix, fixture->checksum);
      body = payload;
    }
  else if (g_str_has_suffix (path, "/all.json"))
    {
      const gchar *platform = mesh_java_runtime_os ();
      const gchar *os = g_str_equal (platform, "mac-os-arm64") ? "mac-os-arm64" : g_str_equal (platform, "mac-os-x64") ? "mac-os"
                                                                                                                       : "linux";
      if (fixture->provider != JAVA_FIXTURE_MOJANG)
        {
          payload = g_strdup_printf ("{\"%s\":{}}", os);
          soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
          soup_server_message_set_response (message, "application/json", SOUP_MEMORY_COPY, payload, strlen (payload));
          return;
        }
      g_autofree gchar *sha1 = g_compute_checksum_for_string (G_CHECKSUM_SHA1, fixture->manifest, -1);
      payload = g_strdup_printf ("{\"%s\":{\"java-runtime-delta\":[{\"version\":{\"name\":\"21.0.13.1-2\"},"
                                 "\"manifest\":{\"url\":\"https://example.test/runtime-manifest.json\",\"sha1\":\"%s\"}}]}}",
                                 os, sha1);
      body = payload;
    }
  else if (fixture->archive && (g_str_has_suffix (path, ".zip") || g_str_has_suffix (path, ".tar.gz")))
    {
      gsize size;
      const gchar *bytes = g_bytes_get_data (fixture->archive, &size);
      soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
      soup_server_message_set_response (message, "application/zip", SOUP_MEMORY_COPY, bytes, size);
      return;
    }
  else if (g_str_equal (path, "/runtime-manifest.json"))
    body = fixture->manifest;
  else if (g_str_equal (path, "/binary"))
    body = "java fixture";
  else
    g_error ("Unexpected Java download fixture request: %s", path);
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "application/json", SOUP_MEMORY_COPY, body, strlen (body));
}

typedef struct
{
  gchar *path;
  GError *error;
  gboolean done;
} JavaDialogResult;

static void
java_dialog_finished (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  JavaDialogResult *download = data;
  download->path = mesh_java_download_dialog_finish (result, &download->error);
  download->done = TRUE;
}

static GtkListBox *
java_dialog_list (GtkWidget *widget, const gchar *title)
{
  if (GTK_IS_FRAME (widget) && g_strcmp0 (gtk_frame_get_label (GTK_FRAME (widget)), title) == 0)
    return GTK_LIST_BOX (find_widget (widget, GTK_TYPE_LIST_BOX, NULL));
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkListBox *list = java_dialog_list (child, title);
      if (list)
        return list;
    }
  return NULL;
}

static GtkListBoxRow *
wait_for_java_row (GtkListBox *list)
{
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  GtkListBoxRow *first;
  while (!(first = gtk_list_box_get_row_at_index (list, 0)) && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_nonnull (first);
  return first;
}

static void
java_download_dialog (gconstpointer data)
{
  if (!requires_display (TRUE))
    return;
  JavaDialogFixture fixture = { .provider = GPOINTER_TO_INT (data) };
  const gchar *platform = mesh_java_runtime_os ();
  if ((fixture.provider == JAVA_FIXTURE_MOJANG && g_str_equal (platform, "linux-arm64")) ||
      ((fixture.provider == JAVA_FIXTURE_MOJANG || fixture.provider == JAVA_FIXTURE_ZULU) && g_str_equal (platform, "linux-riscv64")))
    {
      g_test_skip ("Provider has no direct catalog for this platform");
      return;
    }

  g_autoptr (GError) error = NULL;
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  g_autofree gchar *digest = g_compute_checksum_for_string (G_CHECKSUM_SHA1, "java fixture", -1);
  g_autofree gchar *manifest = g_strdup_printf ("{\"files\":{\"bin/%s\":{\"type\":\"file\",\"executable\":true,"
                                                "\"downloads\":{\"raw\":{\"url\":\"https://example.test/binary\",\"sha1\":\"%s\",\"size\":12}}}}}",
                                                mesh_java_binary_name (), digest);
  fixture.manifest = manifest;
  soup_server_add_handler (server, NULL, java_dialog_response, &fixture, NULL);
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_signal_connect (session, "request-queued", G_CALLBACK (route_local_request), base);
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-java-dialog-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (GBytes) archive = NULL;
  g_autofree gchar *checksum = NULL;
  if (fixture.provider >= JAVA_FIXTURE_ADOPTIUM && fixture.provider <= JAVA_FIXTURE_SEMERU)
    {
      g_autofree gchar *zip = g_build_filename (root, "fixture.zip", NULL);
      g_autofree gchar *binary_name = g_build_filename ("bin", mesh_java_binary_name (), NULL);
      g_autoptr (GBytes) binary = g_bytes_new_static ("java fixture", 12);
      const MeshZipEntry entry = { .name = binary_name, .contents = binary };
      g_assert_true (mesh_zip_write (zip, &entry, 1, NULL, NULL, NULL, &error));
      g_assert_no_error (error);
      g_autoptr (GFile) file = g_file_new_for_path (zip);
      archive = g_file_load_bytes (file, NULL, NULL, &error);
      g_assert_no_error (error);
      checksum = g_compute_checksum_for_bytes (G_CHECKSUM_SHA256, archive);
      fixture.archive = archive;
      fixture.checksum = checksum;
    }
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "JavaDir", g_variant_new_string (root));
  GtkWindow *parent = GTK_WINDOW (adw_window_new ());
  gtk_window_present (parent);
  JavaDialogResult result = { 0 };
  mesh_java_download_dialog_choose (parent, session, settings, java_dialog_finished, &result);
  settle_window_layout ();
  GListModel *windows = gtk_window_get_toplevels ();
  g_autoptr (GtkWindow) window = NULL;
  for (guint i = 0; i < g_list_model_get_n_items (windows); ++i)
    {
      g_autoptr (GtkWindow) item = g_list_model_get_item (windows, i);
      if (gtk_window_get_transient_for (item) == parent && g_strcmp0 (gtk_window_get_title (item), "Download Java") == 0)
        {
          window = g_steal_pointer (&item);
          break;
        }
    }
  g_assert_nonnull (window);
  GtkListBox *providers = java_dialog_list (GTK_WIDGET (window), "Provider");
  const gchar *const icons[] = { "mojang.svg", "adoptium.svg", "azul.svg", "openj9_hex_custom.svg" };
  for (guint i = 0; i < G_N_ELEMENTS (icons); ++i)
    {
      GtkListBoxRow *row = gtk_list_box_get_row_at_index (providers, i);
      g_assert_nonnull (row);
      GtkWidget *image = find_widget (GTK_WIDGET (row), GTK_TYPE_IMAGE, NULL);
      g_assert_nonnull (image);
      GIcon *icon = gtk_image_get_gicon (GTK_IMAGE (image));
      g_assert_true (G_IS_FILE_ICON (icon));
      GFile *file = g_file_icon_get_file (G_FILE_ICON (icon));
      g_autofree gchar *basename = g_file_get_basename (file);
      g_assert_cmpstr (basename, ==, icons[i]);
      g_assert_true (g_file_query_exists (file, NULL));
    }
  gint provider = fixture.provider >= JAVA_FIXTURE_MOJANG ? 0 : MAX (1, fixture.provider);
  gtk_list_box_select_row (providers, gtk_list_box_get_row_at_index (providers, provider));
  GtkListBox *versions = java_dialog_list (GTK_WIDGET (window), "Version");
  GtkListBox *builds = java_dialog_list (GTK_WIDGET (window), "Build");
  GtkWidget *download = find_button (GTK_WIDGET (window), "Download");
  g_assert_nonnull (versions);
  g_assert_nonnull (builds);
  g_assert_nonnull (download);
  g_assert_false (gtk_widget_is_sensitive (download));
  if (fixture.provider == JAVA_FIXTURE_UNAVAILABLE || fixture.provider == JAVA_FIXTURE_MOJANG_EMPTY)
    {
      GtkLabel *status = GTK_LABEL (find_widget (GTK_WIDGET (window), GTK_TYPE_LABEL, "java-download-status"));
      g_assert_nonnull (status);
      const gchar *prefix = fixture.provider == JAVA_FIXTURE_UNAVAILABLE ? "Failed to load versions" : g_str_has_prefix (platform, "linux-") && !g_str_equal (platform, "linux-x64") ? "No builds available"
                                                                                                                                                                                     : "No versions available";
      gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
      while (!g_str_has_prefix (gtk_label_get_text (status), prefix) && g_get_monotonic_time () < deadline)
        {
          iterate ();
          g_usleep (10000);
        }
      g_assert_true (g_str_has_prefix (gtk_label_get_text (status), prefix));
      g_assert_null (gtk_list_box_get_row_at_index (versions, 0));
      g_assert_null (gtk_list_box_get_row_at_index (builds, 0));
      g_assert_false (gtk_widget_is_sensitive (download));
      gtk_window_close (window);
      gtk_window_destroy (parent);
      iterate ();
      g_assert_true (result.done);
      g_assert_true (mesh_fs_remove (root, &error));
      g_assert_no_error (error);
      return;
    }
  gtk_list_box_select_row (versions, wait_for_java_row (versions));
  GtkListBoxRow *build = wait_for_java_row (builds);
  g_assert_true (gtk_list_box_get_selected_row (builds) == build);
  gboolean paged = fixture.provider == JAVA_FIXTURE_ADOPTIUM || fixture.provider == JAVA_FIXTURE_SEMERU;
  if (paged)
    {
      GtkListBoxRow *second = gtk_list_box_get_row_at_index (builds, 1);
      g_assert_nonnull (second);
      gtk_list_box_select_row (builds, second);
    }
  g_assert_null (gtk_list_box_get_row_at_index (builds, paged ? 2 : 1));
  g_assert_true (gtk_widget_is_sensitive (download));
  g_signal_emit_by_name (download, "clicked");
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while (!result.done && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_true (result.done);
  g_assert_no_error (result.error);
  g_autofree gchar *path = result.path;
  static const struct
  {
    const gchar *vendor, *runtime;
  } destinations[] = {
    { NULL, NULL },
    { "eclipse", "eclipse_temurin_jre21.0.13.1+2-21.0.13.1+2" },
    { "azul", "azul_zulu_jre21.0.13+2-21.0.13+2" },
    { "ibm", "ibm_semeru-open_jre21.0.13.1+2-21.0.13.1+2" },
    { "mojang", "java-runtime-delta-21.0.13.1+2" },
  };
  const gchar *vendor = destinations[fixture.provider].vendor;
  const gchar *runtime = destinations[fixture.provider].runtime;
  g_autofree gchar *expected = g_build_filename (root, vendor, runtime, "bin", mesh_java_binary_name (), NULL);
  g_assert_cmpstr (path, ==, expected);
  if (paged)
    g_assert_cmpuint (fixture.pages, ==, 2);
  g_assert_true (g_file_test (path, G_FILE_TEST_IS_REGULAR));
  g_assert_false (gtk_widget_get_visible (GTK_WIDGET (window)));
  g_assert_true (gtk_widget_get_mapped (GTK_WIDGET (parent)));
  gtk_window_destroy (parent);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
microsoft_response (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) query;
  gboolean request_code = g_str_has_suffix (path, "/devicecode");
  const gchar *body = request_code
                          ? "{\"device_code\":\"test-device\",\"user_code\":\"TEST-123\","
                            "\"verification_uri\":\"https://example.org/verify\",\"expires_in\":60,\"interval\":1}"
                      : *(gboolean *) data ? "{\"error\":\"authorization_declined\"}"
                                           : "{\"error\":\"authorization_pending\"}";
  soup_server_message_set_status (message, request_code ? SOUP_STATUS_OK : SOUP_STATUS_BAD_REQUEST, NULL);
  soup_server_message_set_response (message, "application/json", SOUP_MEMORY_COPY, body, strlen (body));
}

static void
microsoft_verification_layout (gconstpointer data)
{
  if (!requires_display (TRUE))
    return;
  gint requested_width = GPOINTER_TO_INT (data);
  g_autoptr (GError) error = NULL;
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  gboolean decline = FALSE;
  soup_server_add_handler (server, NULL, microsoft_response, &decline, NULL);
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_signal_connect (session, "request-queued", G_CALLBACK (route_local_request), base);

  g_autofree gchar *root = g_dir_make_tmp ("meshmc-microsoft-layout-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *account_path = g_build_filename (root, "accounts.json", NULL);
  g_autofree gchar *cape_path = g_build_filename (root, "capes", NULL);
  g_autoptr (MeshAccountList) accounts = mesh_account_list_new (account_path, FALSE);
  g_autoptr (MeshSkinsModel) skins = g_object_new (MESH_TYPE_SKINS_MODEL, NULL);
  g_autoptr (MeshCapeCache) capes = mesh_cape_cache_new (cape_path, session);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "AccountsDialogSplitterState", g_variant_new_string ("200"));
  GtkWindow *window = mesh_accounts_dialog_new (NULL, accounts, skins, capes, settings, session, NULL);
  gtk_window_set_default_size (window, requested_width, 460);
  gtk_window_present (window);
  GtkWidget *qr = find_widget (GTK_WIDGET (window), GTK_TYPE_PICTURE, "microsoft-verification-qr");
  GtkWidget *code = find_widget (GTK_WIDGET (window), GTK_TYPE_LABEL, "microsoft-verification-code");
  GtkWidget *open = find_button (GTK_WIDGET (window), "Open Verification Page");
  g_assert_nonnull (qr);
  g_assert_nonnull (code);
  g_assert_nonnull (open);
  g_assert_false (gtk_widget_get_visible (qr));
  g_assert_null (gtk_widget_get_ancestor (qr, GTK_TYPE_BUTTON));
  g_assert_true (gtk_widget_has_css_class (open, "suggested-action"));
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while (!gtk_widget_get_mapped (qr) && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_true (gtk_widget_get_mapped (qr));
  settle_window_layout ();
  g_assert_true (gtk_widget_get_mapped (open));
  AdwNavigationSplitView *split = ADW_NAVIGATION_SPLIT_VIEW (adw_window_get_content (ADW_WINDOW (window)));
  gint available = gtk_widget_get_width (GTK_WIDGET (split));
  gboolean compact = adw_window_get_current_breakpoint (ADW_WINDOW (window)) != NULL;
  g_test_message ("Accounts requested %d px, allocated %d px (%s)", requested_width, available, compact ? "compact" : "wide");
  g_assert_cmpint (adw_navigation_split_view_get_collapsed (split), ==, compact);
  g_assert_true (adw_navigation_split_view_get_show_content (split));
  g_assert_cmpfloat (adw_navigation_split_view_get_min_sidebar_width (split), ==, 230);
  g_assert_cmpfloat (adw_navigation_split_view_get_max_sidebar_width (split), ==, 240);
  GtkWidget *sidebar = GTK_WIDGET (adw_navigation_split_view_get_sidebar (split));
  g_assert_cmpint (gtk_widget_get_mapped (sidebar), ==, !compact);
  if (!compact)
    {
      gint width = CLAMP ((gint) (available * 0.30), 230, 240);
      g_assert_cmpint (ABS (gtk_widget_get_width (sidebar) - width), <=, 1);
    }
  g_assert_cmpstr (gtk_label_get_text (GTK_LABEL (code)), ==, "TEST-123");
  GtkWidget *page = gtk_widget_get_parent (qr);
  graphene_rect_t qr_bounds, open_bounds;
  g_assert_true (gtk_widget_compute_bounds (qr, page, &qr_bounds));
  g_assert_true (gtk_widget_compute_bounds (open, page, &open_bounds));
  gfloat center = gtk_widget_get_width (page) / 2.0f;
  g_assert_cmpfloat_with_epsilon (qr_bounds.origin.x + qr_bounds.size.width / 2.0f, center, 1.0f);
  g_assert_cmpfloat_with_epsilon (open_bounds.origin.x + open_bounds.size.width / 2.0f, center, 1.0f);
  g_assert_cmpfloat_with_epsilon (open_bounds.origin.y - qr_bounds.origin.y - qr_bounds.size.height, 12.0f, 1.0f);
  GtkWidget *account_menu = find_widget (GTK_WIDGET (window), GTK_TYPE_MENU_BUTTON, "account-actions");
  g_assert_nonnull (account_menu);
  g_assert_false (gtk_widget_get_visible (account_menu));
  GtkWidget *scroll = gtk_widget_get_ancestor (page, GTK_TYPE_SCROLLED_WINDOW);
  g_assert_nonnull (scroll);
  g_assert_cmpint (gtk_widget_get_width (page), >=, gtk_widget_get_width (scroll) - 20);
  GtkWidget *layout = gtk_widget_get_ancestor (scroll, ADW_TYPE_TOOLBAR_VIEW);
  g_assert_nonnull (layout);
  GtkWidget *copy_code = find_button (layout, "Copy Code");
  GtkWidget *copy_link = find_button (layout, "Copy Link");
  GtkWidget *countdown = find_widget (layout, GTK_TYPE_PROGRESS_BAR, NULL);
  g_assert_nonnull (copy_code);
  g_assert_nonnull (copy_link);
  g_assert_nonnull (countdown);
  g_assert_false (gtk_widget_is_ancestor (copy_code, scroll));
  g_assert_false (gtk_widget_is_ancestor (copy_link, scroll));
  g_assert_false (gtk_widget_is_ancestor (countdown, scroll));
  graphene_rect_t bounds;
  g_assert_true (gtk_widget_compute_bounds (countdown, layout, &bounds));
  g_assert_cmpfloat_with_epsilon (bounds.origin.y + bounds.size.height, gtk_widget_get_height (layout), 1.0f);
  decline = TRUE;
  deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while (gtk_widget_get_visible (qr) && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_false (gtk_widget_get_visible (open));
  g_assert_false (gtk_widget_get_visible (qr));
  g_assert_null (gtk_picture_get_paintable (GTK_PICTURE (qr)));
  g_assert_cmpstr (gtk_label_get_text (GTK_LABEL (code)), ==, "");
  gtk_window_destroy (window);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

#ifdef MESH_MODPLATFORM_HTTP
typedef struct
{
  GBytes *webp, *png;
  guint modrinth_icons, atl_icons;
} CatalogFixture;

static void
catalog_response (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  CatalogFixture *fixture = data;
  const gchar *body = NULL;
  const gchar *type = "application/json";
  GBytes *image = NULL;
  if (g_str_has_suffix (path, "/launcher/json/packsnew.json"))
    body = "[{\"id\":1,\"name\":\"Test Pack\",\"type\":\"public\","
           "\"versions\":[{\"version\":\"1.0\",\"minecraft\":\"1.21\"}]}]";
  else if (g_str_has_suffix (path, "/launcher/images/testpack.png"))
    {
      ++fixture->atl_icons;
      type = "image/png";
      image = fixture->png;
    }
  else if (g_str_equal (path, "/v2/search"))
    body = query && g_strcmp0 (g_hash_table_lookup (query, "query"), "missing project") == 0
               ? "{\"total_hits\":0,\"hits\":[]}"
               : "{\"total_hits\":1,\"hits\":[{\"project_id\":\"Example\",\"title\":\"Project\","
                 "\"icon_url\":\"https://cdn.modrinth.com/data/Example/icon_96.webp\"}]}";
  else if (g_str_equal (path, "/v2/tag/category"))
    body = "[]";
  else if (g_str_equal (path, "/data/Example/icon_96.webp"))
    {
      ++fixture->modrinth_icons;
      type = "image/webp";
      image = fixture->webp;
    }
  if (!body && !image)
    {
      soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
      return;
    }
  gsize size = body ? strlen (body) : 0;
  if (image)
    body = g_bytes_get_data (image, &size);
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, type, SOUP_MEMORY_COPY, body, size);
}

static void
assert_catalog_icon (GtkWidget *list, gint width, gint height)
{
  g_assert_nonnull (list);
  GtkSelectionModel *selection = gtk_list_view_get_model (GTK_LIST_VIEW (list));
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  do
    {
      iterate ();
      g_autoptr (MeshContentProject) project = g_list_model_get_item (G_LIST_MODEL (selection), 0);
      g_assert_true (!project || MESH_IS_CONTENT_PROJECT (project));
      GdkTexture *icon = project ? mesh_content_project_icon (project) : NULL;
      GtkWidget *picture = find_widget (list, GTK_TYPE_PICTURE, NULL);
      if (icon && picture && gtk_picture_get_paintable (GTK_PICTURE (picture)))
        {
          g_assert_cmpint (gdk_texture_get_width (icon), ==, width);
          g_assert_cmpint (gdk_texture_get_height (icon), ==, height);
          return;
        }
      g_usleep (10000);
    }
  while (g_get_monotonic_time () < deadline);
  g_autoptr (MeshContentProject) project = g_list_model_get_item (G_LIST_MODEL (selection), 0);
  GtkWidget *first = gtk_widget_get_first_child (list);
  g_error ("Catalogue icon never reached its list row (items %u, icon %d, mapped %d, size %dx%d, first child %s)",
           g_list_model_get_n_items (G_LIST_MODEL (selection)), project && mesh_content_project_icon (project),
           gtk_widget_get_mapped (list), gtk_widget_get_width (list), gtk_widget_get_height (list),
           first ? G_OBJECT_TYPE_NAME (first) : "none");
}

static void
catalog_icons (void)
{
  if (!requires_display (TRUE))
    return;
  const guint8 pixels[] = { 255, 0, 0, 255, 0, 255, 0, 128 };
  guint8 *encoded = NULL;
  gsize encoded_size = WebPEncodeLosslessRGBA (pixels, 2, 1, 8, &encoded);
  g_assert_cmpuint (encoded_size, >, 0);
  g_autoptr (GBytes) webp = g_bytes_new_with_free_func (encoded, encoded_size, WebPFree, encoded);
  g_autoptr (GdkPixbuf) pixbuf = gdk_pixbuf_new (GDK_COLORSPACE_RGB, FALSE, 8, 3, 2);
  gdk_pixbuf_fill (pixbuf, 0x0044ffff);
  gchar *png_data = NULL;
  gsize png_size = 0;
  g_assert_true (gdk_pixbuf_save_to_buffer (pixbuf, &png_data, &png_size, "png", NULL, NULL));
  g_autoptr (GBytes) png = g_bytes_new_take (png_data, png_size);
  CatalogFixture fixture = { webp, png, 0, 0 };
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  soup_server_add_handler (server, NULL, catalog_response, &fixture, NULL);
  g_autoptr (GError) error = NULL;
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_signal_connect (session, "request-queued", G_CALLBACK (route_local_request), base);
  const MeshContentType types[] = { MESH_CONTENT_MOD, MESH_CONTENT_SHADER_PACK, MESH_CONTENT_DATA_PACK, MESH_CONTENT_RESOURCE_PACK };
  for (guint i = 0; i <= G_N_ELEMENTS (types); ++i)
    {
      g_autoptr (MeshContentProviderModel) model = i < G_N_ELEMENTS (types)
                                                       ? mesh_content_provider_model_new (session, MESH_CONTENT_MODRINTH, types[i])
                                                       : mesh_content_provider_model_new_packs (session, MESH_CONTENT_MODRINTH);
      GtkWindow *window = GTK_WINDOW (gtk_window_new ());
      gtk_window_set_default_size (window, 600, 400);
      GtkSelectionModel *selection = GTK_SELECTION_MODEL (gtk_no_selection_new (g_object_ref (mesh_content_provider_model_items (model))));
      GtkWidget *list = gtk_list_view_new (selection, mesh_project_item_delegate_new (model, NULL, "centralmods", NULL, NULL));
      GtkWidget *scroll = gtk_scrolled_window_new ();
      gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), list);
      gtk_window_set_child (window, scroll);
      gtk_window_present (window);
      mesh_content_provider_model_search (model, &(MeshContentSearch){ 0 });
      assert_catalog_icon (list, 2, 1);
      gtk_window_destroy (window);
      iterate ();
    }
  g_assert_cmpuint (fixture.modrinth_icons, ==, 5);

  g_autofree gchar *root = g_dir_make_tmp ("meshmc-atl-icons-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autofree gchar *icon_path = g_build_filename (root, "icons", NULL);
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icon_path, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  GtkWindow *window = mesh_new_instance_dialog_new (NULL, instances, icons, NULL, NULL);
  MeshPageSpec atl = mesh_atl_page_new (window, NULL, session, NULL);
  mesh_new_instance_dialog_add_page (window, &atl);
  mesh_new_instance_dialog_choose (window, "atl", NULL, NULL);
  GtkPaned *paned = GTK_PANED (find_widget (atl.content, GTK_TYPE_PANED, NULL));
  g_assert_true (ADW_IS_BREAKPOINT_BIN (gtk_widget_get_parent (GTK_WIDGET (paned))));
  GtkScrolledWindow *scroll = GTK_SCROLLED_WINDOW (gtk_paned_get_start_child (paned));
  GtkWidget *list = gtk_scrolled_window_get_child (scroll);
  assert_catalog_icon (list, 3, 2);
  GtkSingleSelection *selection = GTK_SINGLE_SELECTION (gtk_list_view_get_model (GTK_LIST_VIEW (list)));
  g_assert_cmpuint (gtk_single_selection_get_selected (selection), ==, GTK_INVALID_LIST_POSITION);
  gtk_single_selection_set_selected (selection, 0);
  iterate ();
  g_assert_cmpuint (fixture.atl_icons, ==, 1);
  gtk_window_destroy (window);
  iterate ();

  put (root, "instances/catalog/instance.cfg", "InstanceType=OneSix\nname=Fixture\n");
  put (root, "instances/catalog/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_assert_true (mesh_instance_list_reload (instances, &error));
  g_assert_no_error (error);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "catalog");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));
  GtkWindow *downloads = mesh_download_content_dialog_new (NULL, MESH_MINECRAFT_INSTANCE (instance), NULL, MESH_CONTENT_MOD);
  mesh_content_provider_pages_add (downloads, MESH_MINECRAFT_INSTANCE (instance), MESH_CONTENT_MOD, NULL, session, NULL);
  gtk_window_set_default_size (downloads, 520, 450);
  mesh_download_content_dialog_choose (downloads, NULL, NULL);
  settle_window_layout ();
  GtkStack *pages = GTK_STACK (find_widget (GTK_WIDGET (downloads), GTK_TYPE_STACK, NULL));
  g_assert_nonnull (pages);
  GtkWidget *provider = gtk_stack_get_visible_child (pages);
  g_assert_nonnull (provider);
  g_assert_nonnull (find_widget (provider, ADW_TYPE_BREAKPOINT_BIN, NULL));
  GtkWidget *search = find_widget (provider, GTK_TYPE_SEARCH_ENTRY, NULL);
  g_assert_nonnull (search);
  g_assert_true (gtk_widget_get_mapped (search));
  g_assert_cmpstr (gtk_search_entry_get_placeholder_text (GTK_SEARCH_ENTRY (search)), ==, "Search for mods");
  GtkWidget *search_bar = gtk_widget_get_parent (search);
  g_assert_cmpint (gtk_orientable_get_orientation (GTK_ORIENTABLE (search_bar)), ==, GTK_ORIENTATION_VERTICAL);
  GtkWidget *filters = find_button (provider, "Filter options");
  GtkWidget *revealer = find_widget (provider, GTK_TYPE_REVEALER, NULL);
  g_assert_true (GTK_IS_TOGGLE_BUTTON (filters));
  g_assert_nonnull (revealer);
  g_assert_true (gtk_widget_grab_focus (filters));
  g_assert_false (gtk_revealer_get_reveal_child (GTK_REVEALER (revealer)));
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (filters), TRUE);
  g_assert_true (gtk_revealer_get_reveal_child (GTK_REVEALER (revealer)));
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (filters), FALSE);
  g_assert_false (gtk_revealer_get_reveal_child (GTK_REVEALER (revealer)));

  g_autoptr (GListModel) controllers = gtk_widget_observe_controllers (provider);
  guint key;
  GdkModifierType modifiers;
  g_assert_true (gtk_accelerator_parse ("<Primary>f", &key, &modifiers));
  gboolean handled = FALSE;
  for (guint i = 0; i < g_list_model_get_n_items (controllers) && !handled; ++i)
    {
      g_autoptr (GtkEventController) controller = g_list_model_get_item (controllers, i);
      if (GTK_IS_EVENT_CONTROLLER_KEY (controller))
        g_signal_emit_by_name (controller, "key-pressed", key, 0, modifiers, &handled);
    }
  g_assert_true (handled);
  GtkWidget *focus = gtk_window_get_focus (downloads);
  g_assert_true (focus == search || (focus && gtk_widget_is_ancestor (focus, search)));
  GtkWidget *empty = find_widget (provider, ADW_TYPE_STATUS_PAGE, NULL);
  g_assert_nonnull (empty);
  gtk_editable_set_text (GTK_EDITABLE (search), "missing project");
  g_signal_emit_by_name (search, "activate");
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while (!gtk_widget_get_mapped (empty) && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (1000);
    }
  g_assert_true (gtk_widget_get_mapped (empty));
  g_assert_cmpstr (adw_status_page_get_title (ADW_STATUS_PAGE (empty)), ==, "No Results");
  gtk_window_destroy (downloads);
  iterate ();
  g_assert_true (mesh_fs_remove (root, NULL));
}
#endif

static GtkPopover *
assert_action_bar (GtkWidget *page, const gchar *name)
{
  GtkWidget *bar = find_widget (page, GTK_TYPE_BOX, name);
  g_assert_nonnull (bar);
  g_assert_cmpint (gtk_orientable_get_orientation (GTK_ORIENTABLE (bar)), ==, GTK_ORIENTATION_HORIZONTAL);
  g_assert_true (bar == gtk_widget_get_first_child (page));
  GtkWidget *button = find_widget (bar, GTK_TYPE_MENU_BUTTON, NULL);
  g_assert_nonnull (button);
  g_assert_cmpstr (gtk_menu_button_get_icon_name (GTK_MENU_BUTTON (button)), ==, "view-more-symbolic");
  GtkPopover *popover = gtk_menu_button_get_popover (GTK_MENU_BUTTON (button));
  g_assert_true (GTK_IS_POPOVER (popover));
  return popover;
}

static GtkWidget *
find_menu_item (GtkWidget *widget, const gchar *label)
{
  if (GTK_IS_LABEL (widget) && g_str_equal (gtk_label_get_text (GTK_LABEL (widget)), label))
    for (GtkWidget *parent = gtk_widget_get_parent (widget); parent; parent = gtk_widget_get_parent (parent))
      if (GTK_IS_ACTIONABLE (parent))
        return parent;
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *item = find_menu_item (child, label);
      if (item)
        return item;
    }
  return NULL;
}

static void
action_activated (GSimpleAction *action, GVariant *value, gboolean *activated)
{
  (void) action;
  (void) value;
  *activated = TRUE;
}

static MeshMinecraftAccount *
test_account (const gchar *profile, const gchar *xid)
{
  g_autofree gchar *data = g_strdup_printf ("{\"type\":\"MSA\",\"xrp-main\":{\"extra\":{\"xid\":\"%s\"}},"
                                            "\"profile\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"%s\"}}",
                                            xid, profile);
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonParser) parser = json_parser_new ();
  g_assert_true (json_parser_load_from_data (parser, data, -1, &error));
  g_assert_no_error (error);
  MeshMinecraftAccount *account = mesh_minecraft_account_read (json_node_get_object (json_parser_get_root (parser)), &error);
  g_assert_no_error (error);
  g_assert_nonnull (account);
  return account;
}

static void
profile_account_menu (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-profile-menu-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *accounts_path = g_build_filename (root, "accounts.json", NULL);
  g_autofree gchar *cape_path = g_build_filename (root, "capes", NULL);
  g_autoptr (MeshAccountList) accounts = mesh_account_list_new (accounts_path, FALSE);
  g_autoptr (MeshMinecraftAccount) other = test_account ("OtherPlayer", "100");
  g_autoptr (MeshMinecraftAccount) selected = test_account ("SelectedPlayer", "200");
  g_autoptr (MeshMinecraftAccount) added_other = mesh_account_list_add (accounts, other, &error);
  g_assert_no_error (error);
  g_assert_nonnull (added_other);
  g_autoptr (MeshMinecraftAccount) added_selected = mesh_account_list_add (accounts, selected, &error);
  g_assert_no_error (error);
  g_assert_nonnull (added_selected);
  g_assert_true (mesh_account_list_set_default (accounts, other, &error));
  g_assert_no_error (error);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_autoptr (MeshSkinsModel) skins = g_object_new (MESH_TYPE_SKINS_MODEL, NULL);
  g_autoptr (MeshCapeCache) capes = mesh_cape_cache_new (cape_path, session);
  GtkWindow *window = mesh_accounts_dialog_new (NULL, accounts, skins, capes, NULL, session, mesh_minecraft_account_id (selected));
  gtk_window_set_default_size (window, 400, 550);
  gtk_window_present (window);
  settle_window_layout ();

  AdwNavigationSplitView *split = ADW_NAVIGATION_SPLIT_VIEW (find_widget (GTK_WIDGET (window), ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL));
  g_assert_nonnull (split);
  g_assert_true (adw_navigation_split_view_get_collapsed (split));
  g_assert_true (adw_navigation_split_view_get_show_content (split));
  GtkWidget *panels = find_widget (GTK_WIDGET (window), GTK_TYPE_BOX, "account-skin-panels");
  g_assert_nonnull (panels);
  g_assert_cmpint (gtk_orientable_get_orientation (GTK_ORIENTABLE (panels)), ==, GTK_ORIENTATION_VERTICAL);
  adw_navigation_split_view_set_show_content (split, FALSE);
  settle_window_layout ();
  GtkListBox *list = GTK_LIST_BOX (find_widget (GTK_WIDGET (window), GTK_TYPE_LIST_BOX, "accounts-list"));
  g_assert_nonnull (list);
  g_assert_true (gtk_widget_get_mapped (GTK_WIDGET (list)));
  GtkListBoxRow *row = gtk_list_box_get_selected_row (list);
  g_assert_nonnull (row);
  g_signal_emit_by_name (list, "row-activated", row);
  settle_window_layout ();
  g_assert_true (adw_navigation_split_view_get_show_content (split));

  GtkWidget *menu = find_widget (GTK_WIDGET (window), GTK_TYPE_MENU_BUTTON, "account-actions");
  g_assert_nonnull (menu);
  g_assert_true (gtk_widget_get_mapped (menu));
  g_assert_nonnull (gtk_widget_get_ancestor (menu, ADW_TYPE_HEADER_BAR));
  g_assert_cmpstr (gtk_menu_button_get_icon_name (GTK_MENU_BUTTON (menu)), ==, "view-more-symbolic");
  GtkWidget *apply = find_button (GTK_WIDGET (window), "Apply Changes");
  g_assert_nonnull (apply);
  g_assert_true (gtk_widget_get_mapped (apply));
  g_assert_true (ADW_IS_WRAP_BOX (gtk_widget_get_parent (apply)));

  GtkWidget *popover = GTK_WIDGET (gtk_menu_button_get_popover (GTK_MENU_BUTTON (menu)));
  GtkWidget *make_default = find_menu_item (popover, "Set as Default");
  GtkWidget *refresh = find_menu_item (popover, "Refresh Account");
  g_assert_nonnull (make_default);
  g_assert_nonnull (refresh);
  g_assert_true (gtk_widget_is_sensitive (refresh));

  GtkWidget *preview = find_widget (GTK_WIDGET (window), MESH_TYPE_SKIN_WIDGET, NULL);
  g_assert_nonnull (preview);
  g_assert_true (gtk_widget_get_realized (preview));
  g_assert_no_error (gtk_gl_area_get_error (GTK_GL_AREA (preview)));

  g_assert_true (gtk_widget_activate_action (menu, "account.set-default", NULL));
  g_assert_true (mesh_account_list_default (accounts) == selected);
  g_assert_false (gtk_widget_is_sensitive (make_default));

  mesh_minecraft_account_set_state (selected, MESH_ACCOUNT_EXPIRED);
  refresh = find_menu_item (popover, "Refresh Account");
  g_assert_true (!refresh || !gtk_widget_get_visible (refresh));
  GtkWidget *sign_out = find_menu_item (popover, "Sign Out");
  g_assert_nonnull (sign_out);
  g_assert_true (gtk_widget_activate_action (menu, "account.sign-out", NULL));
  g_assert_cmpuint (g_list_model_get_n_items (mesh_account_list_model (accounts)), ==, 1);
  g_autoptr (MeshMinecraftAccount) remaining = g_list_model_get_item (mesh_account_list_model (accounts), 0);
  g_assert_true (remaining == other);
  {
    g_autoptr (GtkWindow) hold = g_object_ref (window);
    gtk_window_close (window);
    g_assert_false (gtk_widget_get_mapped (GTK_WIDGET (window)));
  }
  /* Process native window teardown before the next test opens its window. */
  settle_window_layout ();
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
library_header_and_search (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-library-window-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (GtkApplication) app = GTK_APPLICATION (adw_application_new ("org.gnome.gitlab.msduman.MeshMC.Tests.Library", G_APPLICATION_NON_UNIQUE));
  gboolean registered = g_application_register (G_APPLICATION (app), NULL, &error);
  g_assert_no_error (error);
  g_assert_true (registered);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "SelectedInstance", g_variant_new_string (""));
  mesh_settings_register_key (settings, "InstanceIconSize", g_variant_new_int32 (120));
  mesh_settings_register_key (settings, "ShowGlobalGameTime", g_variant_new_boolean (TRUE));
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  GdkDisplay *display = gdk_display_get_default ();
  g_autoptr (MeshThemeManager) themes = mesh_theme_manager_new (display);
  g_autofree gchar *icon_dir = g_build_filename (root, "icons", NULL);
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icon_dir, NULL, gtk_icon_theme_get_for_display (display), settings, &error);
  g_assert_no_error (error);
  g_autofree gchar *accounts_path = g_build_filename (root, "accounts.json", NULL);
  g_autoptr (MeshAccountList) accounts = mesh_account_list_new (accounts_path, FALSE);
  g_autoptr (MeshJavaInstallList) runtimes = mesh_java_install_list_new (settings, NULL, NULL);
  MeshServices services = {
    .gtk = app,
    .settings = settings,
    .instances = instances,
    .themes = themes,
    .icons = icons,
    .accounts = accounts,
    .runtimes = runtimes,
  };

  GtkWindow *window = mesh_main_window_new (NULL, &services);
  g_assert_false (g_action_group_has_action (G_ACTION_GROUP (window), "news"));
  g_assert_false (g_action_group_has_action (G_ACTION_GROUP (window), "more-news"));
  g_assert_false (g_action_group_has_action (G_ACTION_GROUP (window), "discord"));
  g_assert_false (g_action_group_has_action (G_ACTION_GROUP (window), "reddit"));
  g_assert_false (g_action_group_has_action (G_ACTION_GROUP (window), "support"));
  g_assert_true (g_action_group_has_action (G_ACTION_GROUP (window), "bug"));
  gtk_window_set_default_size (window, 420, 500);
  gtk_window_present (window);
  settle_window_layout ();
  GtkWidget *library = find_widget (GTK_WIDGET (window), GTK_TYPE_OVERLAY, "instanceView");
  g_assert_nonnull (library);
  GtkWidget *launch = find_widget (GTK_WIDGET (window), ADW_TYPE_SPLIT_BUTTON, "launch-instance");
  g_assert_nonnull (launch);
  g_assert_true (ADW_IS_HEADER_BAR (gtk_widget_get_ancestor (launch, ADW_TYPE_HEADER_BAR)));
  g_assert_false (gtk_widget_is_sensitive (launch));
  g_assert_false (gtk_widget_get_mapped (launch));
  GtkWidget *compact_launch = find_widget (GTK_WIDGET (window), GTK_TYPE_BUTTON, "compact-launch-instance");
  g_assert_nonnull (compact_launch);
  g_assert_true (gtk_widget_get_mapped (compact_launch));
  GtkSearchBar *search = GTK_SEARCH_BAR (find_widget (GTK_WIDGET (window), GTK_TYPE_SEARCH_BAR, NULL));
  g_assert_nonnull (search);
  GtkToggleButton *search_toggle = GTK_TOGGLE_BUTTON (find_widget (GTK_WIDGET (window), GTK_TYPE_TOGGLE_BUTTON, "library-search-toggle"));
  g_assert_nonnull (search_toggle);
  g_assert_cmpstr (gtk_widget_get_tooltip_text (GTK_WIDGET (search_toggle)), ==, "Search Instances");
  const gchar *const shortcuts[][2] = {
    { "<Primary>f", "win.search" },
    { "<Primary>o", "win.import" },
    { "<Primary>r", "win.reload" },
    { "F5", "win.reload" },
    { "<Primary>0", "win.zoom-reset" },
    { "F1", "win.help" },
    { "F10", "win.show-menu" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (shortcuts); ++i)
    {
      g_auto (GStrv) actions = gtk_application_get_actions_for_accel (app, shortcuts[i][0]);
      g_assert_true (g_strv_contains ((const gchar *const *) actions, shortcuts[i][1]));
    }
  g_assert_true (g_action_group_has_action (G_ACTION_GROUP (window), "help"));
#ifdef __APPLE__
  g_assert_null (mesh_build_config.help_uri);
#endif
  g_assert_false (gtk_search_bar_get_search_mode (search));
  g_assert_false (gtk_widget_is_sensitive (GTK_WIDGET (search_toggle)));
  g_assert_false (g_action_group_get_action_enabled (G_ACTION_GROUP (window), "search"));
  g_assert_null (gtk_search_bar_get_key_capture_widget (search));
  GtkWidget *empty = find_widget (library, ADW_TYPE_STATUS_PAGE, "empty-library");
  GtkWidget *no_results = find_widget (library, ADW_TYPE_STATUS_PAGE, "no-search-results");
  g_assert_nonnull (empty);
  g_assert_nonnull (no_results);
  g_assert_true (gtk_widget_get_visible (empty));
  GtkWidget *empty_actions = adw_status_page_get_child (ADW_STATUS_PAGE (empty));
  GtkWidget *import = gtk_widget_get_last_child (empty_actions);
  g_assert_cmpstr (gtk_actionable_get_action_name (GTK_ACTIONABLE (import)), ==, "win.import");
  GtkWidget *instance_menu = find_widget (GTK_WIDGET (window), GTK_TYPE_MENU_BUTTON, "library-instance-menu");
  g_assert_nonnull (instance_menu);
  g_assert_false (gtk_widget_get_visible (instance_menu));

  put (root, "instances/alpha/instance.cfg", "InstanceType=OneSix\nname=Alpha\ntotalTimePlayed=3660\n");
  put (root, "instances/alpha/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  put (root, "instances/beta/instance.cfg", "InstanceType=OneSix\nname=Beta\n");
  put (root, "instances/beta/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_assert_true (mesh_instance_list_reload (instances, &error));
  g_assert_no_error (error);
  iterate ();
  g_assert_false (gtk_widget_get_visible (empty));
  g_assert_true (gtk_widget_is_sensitive (GTK_WIDGET (search_toggle)));
  g_assert_true (gtk_search_bar_get_key_capture_widget (search) == library);
  g_assert_true (mesh_instance_view_select (library, "alpha"));
  g_assert_true (gtk_widget_get_visible (instance_menu));
  GtkMenuButton *view_menu = GTK_MENU_BUTTON (find_widget (GTK_WIDGET (window), GTK_TYPE_MENU_BUTTON, "library-view-menu"));
  g_assert_nonnull (view_menu);
  g_assert_nonnull (gtk_widget_get_tooltip_text (GTK_WIDGET (view_menu)));
  GtkPopover *view_options = gtk_menu_button_get_popover (view_menu);
  GtkLabel *time = GTK_LABEL (find_widget (GTK_WIDGET (view_options), GTK_TYPE_LABEL, "library-playtime"));
  g_assert_nonnull (time);
  g_assert_nonnull (strstr (gtk_label_get_text (time), "1h"));
  g_assert_true (gtk_widget_activate_action (GTK_WIDGET (window), "win.search", NULL));
  g_assert_true (gtk_search_bar_get_search_mode (search));
  g_assert_true (gtk_toggle_button_get_active (search_toggle));
  GtkWidget *entry = gtk_search_bar_get_child (search);
  GtkWidget *focus = gtk_window_get_focus (window);
  g_assert_true (focus == entry || (focus && gtk_widget_is_ancestor (focus, entry)));
  gtk_editable_set_text (GTK_EDITABLE (entry), "BETA");
  g_signal_emit_by_name (entry, "search-changed");
  g_assert_false (mesh_instance_view_select (library, "alpha"));
  g_assert_true (mesh_instance_view_select (library, "beta"));
  g_assert_true (gtk_widget_activate_action (GTK_WIDGET (window), "win.search", NULL));
  g_assert_true (gtk_search_bar_get_search_mode (search));
  g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "BETA");
  gtk_editable_set_text (GTK_EDITABLE (entry), "no such instance");
  g_signal_emit_by_name (entry, "search-changed");
  g_assert_true (gtk_widget_get_visible (no_results));
  g_assert_false (gtk_widget_get_visible (empty));
  g_assert_null (mesh_instance_view_selected (library));
  g_assert_false (gtk_widget_get_visible (instance_menu));
  GtkWidget *clear = adw_status_page_get_child (ADW_STATUS_PAGE (no_results));
  g_assert_true (GTK_IS_BUTTON (clear));
  g_signal_emit_by_name (clear, "clicked");
  g_assert_true (gtk_search_bar_get_search_mode (search));
  g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "");
  g_assert_false (gtk_widget_get_visible (no_results));
  g_signal_emit_by_name (entry, "stop-search");
  g_assert_false (gtk_search_bar_get_search_mode (search));
  g_assert_false (gtk_toggle_button_get_active (search_toggle));
  g_assert_true (mesh_instance_view_select (library, "alpha"));
  g_assert_false (gtk_widget_get_visible (no_results));
  gtk_toggle_button_set_active (search_toggle, TRUE);
  g_assert_true (gtk_search_bar_get_search_mode (search));
  g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "");
  gtk_toggle_button_set_active (search_toggle, FALSE);
  g_assert_false (gtk_search_bar_get_search_mode (search));
  settle_window_layout ();
  GtkWidget *icon = find_widget (library, GTK_TYPE_PICTURE, "instance-icon");
  g_assert_nonnull (icon);
  g_assert_true (gtk_widget_get_mapped (icon));
  graphene_rect_t bounds;
  GtkWidget *tile = gtk_widget_get_ancestor (icon, GTK_TYPE_FLOW_BOX_CHILD);
  g_assert_nonnull (tile);
  g_assert_true (gtk_widget_compute_bounds (tile, library, &bounds));
  gdouble x = bounds.origin.x + 5, y = bounds.origin.y + 5;
  GtkWidget *picked = gtk_widget_pick (library, x, y, GTK_PICK_DEFAULT);
  g_assert_true (picked == tile || (picked && gtk_widget_is_ancestor (picked, tile)));
  g_autoptr (GListModel) controllers = gtk_widget_observe_controllers (library);
  for (guint i = 0; i < g_list_model_get_n_items (controllers); ++i)
    {
      g_autoptr (GtkEventController) controller = g_list_model_get_item (controllers, i);
      if (GTK_IS_GESTURE_CLICK (controller) && gtk_gesture_single_get_button (GTK_GESTURE_SINGLE (controller)) == GDK_BUTTON_SECONDARY)
        g_signal_emit_by_name (controller, "pressed", 1, x, y);
    }
  GtkWidget *context = find_widget (library, GTK_TYPE_POPOVER_MENU, NULL);
  g_assert_nonnull (context);
  settle_window_layout ();
  GtkWidget *rename = find_menu_item (context, "Rename");
  g_assert_nonnull (rename);
  gboolean renamed = FALSE;
  GAction *rename_action = g_action_map_lookup_action (G_ACTION_MAP (window), "rename");
  g_signal_connect (rename_action, "activate", G_CALLBACK (action_activated), &renamed);
  g_signal_emit_by_name (rename, "clicked");
  g_assert_true (renamed);
  iterate ();
  g_assert_null (find_widget (library, GTK_TYPE_POPOVER_MENU, NULL));

  g_autoptr (GtkEventController) context_keys = NULL;
  for (guint i = 0; i < g_list_model_get_n_items (controllers); ++i)
    {
      g_autoptr (GtkEventController) controller = g_list_model_get_item (controllers, i);
      if (GTK_IS_EVENT_CONTROLLER_KEY (controller))
        context_keys = g_steal_pointer (&controller);
    }
  g_assert_nonnull (context_keys);
  const guint menu_keys[] = { GDK_KEY_Menu, GDK_KEY_F10 };
  for (guint i = 0; i < G_N_ELEMENTS (menu_keys); ++i)
    {
      g_assert_true (gtk_widget_grab_focus (tile));
      gboolean handled = FALSE;
      g_signal_emit_by_name (context_keys, "key-pressed", menu_keys[i], 0, i ? GDK_SHIFT_MASK : 0, &handled);
      g_assert_true (handled);
      context = find_widget (library, GTK_TYPE_POPOVER_MENU, NULL);
      g_assert_nonnull (context);
      settle_window_layout ();
      g_assert_nonnull (find_menu_item (context, "Rename"));
      gtk_popover_popdown (GTK_POPOVER (context));
      settle_window_layout ();
      g_assert_null (find_widget (library, GTK_TYPE_POPOVER_MENU, NULL));
    }
  g_autoptr (GVariant) size = mesh_settings_get (settings, "InstanceIconSize");
  g_assert_cmpint (g_variant_get_int32 (size), ==, 112);
  mesh_custom_message_box_show (GTK_WIDGET (window), "Fixture", "Close the message first");
  settle_window_layout ();
  g_assert_nonnull (adw_application_window_get_visible_dialog (ADW_APPLICATION_WINDOW (window)));
  gtk_window_close (window);
  settle_window_layout ();
  g_assert_true (gtk_widget_get_visible (GTK_WIDGET (window)));
  g_assert_null (adw_application_window_get_visible_dialog (ADW_APPLICATION_WINDOW (window)));

  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "alpha");
  GtkWindow *instance_window = mesh_instance_window_new (NULL, &services, instance);
  MeshPageSpec preferences = { .id = "example", .title = "Example", .content = gtk_label_new ("Fixture") };
  GtkWindow *modal = mesh_page_dialog_new (window, "Preferences", NULL, &preferences, 1, "example");
  gtk_window_set_application (modal, app);
  gtk_window_set_modal (modal, TRUE);
  g_assert_true (gtk_window_get_group (modal) == gtk_window_get_group (window));
  g_assert_true (gtk_window_get_group (modal) != gtk_window_get_group (instance_window));
  mesh_instance_window_select (instance_window, "settings");
  gtk_window_present (instance_window);
  gtk_window_present (modal);
  settle_window_layout ();
  activate_titlebar_close (instance_window);
  g_assert_true (gtk_widget_get_visible (GTK_WIDGET (modal)));
  gtk_window_close (modal);
  settle_window_layout ();
  activate_titlebar_close (window);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static GtkWindow *
application_test_window (GApplication *app, const gchar *name)
{
  for (GList *it = gtk_application_get_windows (GTK_APPLICATION (app)); it; it = it->next)
    if (g_strcmp0 (gtk_widget_get_name (it->data), name) == 0)
      return it->data;
  return NULL;
}

typedef struct
{
  gboolean preferences;
  gboolean default_directory;
} LifecycleScenario;

static gboolean
application_lifecycle_step (gpointer data)
{
  LifecycleScenario *scenario = data;
  GApplication *app = g_application_get_default ();
  if (!app || !g_application_get_is_registered (app))
    return G_SOURCE_CONTINUE;
  GtkWindow *main = application_test_window (app, "MainWindow");
  if (!main)
    return G_SOURCE_CONTINUE;
  if (!scenario->preferences)
    {
      const gchar *id = mesh_desktop_application_id ();
      g_autofree gchar *custom_prefix = g_strconcat (id, ".data", NULL);
      if (scenario->default_directory)
        g_assert_cmpstr (g_application_get_application_id (app), ==, id);
      else
        g_assert_true (g_str_has_prefix (g_application_get_application_id (app), custom_prefix));
      g_action_group_activate_action (G_ACTION_GROUP (app), "preferences", NULL);
      scenario->preferences = TRUE;
      return G_SOURCE_CONTINUE;
    }
  for (GList *it = gtk_application_get_windows (GTK_APPLICATION (app)); it; it = it->next)
    {
      GtkWindow *window = it->data;
      if (g_strcmp0 (gtk_window_get_title (window), "Preferences") != 0)
        continue;
      g_assert_true (gtk_window_get_modal (window));
      g_assert_true (gtk_window_get_transient_for (window) == main);
      gtk_window_close (window);
      g_action_group_activate_action (G_ACTION_GROUP (app), "quit", NULL);
      return G_SOURCE_REMOVE;
    }
  return G_SOURCE_CONTINUE;
}

typedef struct
{
  guint step;
  AdwDialog *previous;
} DemoScenario;

static gboolean
application_demo_step (gpointer data)
{
  DemoScenario *scenario = data;
  GApplication *app = g_application_get_default ();
  if (!app || !g_application_get_is_registered (app))
    return G_SOURCE_CONTINUE;
  GtkWindow *main = application_test_window (app, "MainWindow");
  if (!main)
    return G_SOURCE_CONTINUE;
  AdwDialog *dialog = adw_application_window_get_visible_dialog (ADW_APPLICATION_WINDOW (main));
  if (scenario->step == 3 && !dialog)
    {
      g_action_group_activate_action (G_ACTION_GROUP (app), "quit", NULL);
      return G_SOURCE_REMOVE;
    }
  if (dialog == scenario->previous || !ADW_IS_ALERT_DIALOG (dialog) || !gtk_widget_get_mapped (GTK_WIDGET (dialog)))
    return G_SOURCE_CONTINUE;
  AdwAlertDialog *alert = ADW_ALERT_DIALOG (dialog);
  const gchar *response;
  if (scenario->step == 0)
    {
      g_assert_cmpstr (adw_alert_dialog_get_heading (alert), ==, "No Accounts");
      g_assert_true (adw_alert_dialog_has_response (alert, "accounts"));
      g_assert_true (adw_alert_dialog_has_response (alert, "demo"));
      response = "demo";
    }
  else if (scenario->step < 3 && g_strcmp0 (adw_alert_dialog_get_heading (alert), "Demo Player Name") == 0)
    {
      GtkWidget *entry = adw_alert_dialog_get_extra_child (alert);
      g_assert_true (GTK_IS_ENTRY (entry));
      if (scenario->step == 1)
        {
          gtk_editable_set_text (GTK_EDITABLE (entry), "invalid name");
          response = "ok";
        }
      else
        {
          g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "invalid name");
          response = "cancel";
        }
    }
  else
    return G_SOURCE_CONTINUE;
  GtkWidget *button = find_button (GTK_WIDGET (alert), adw_alert_dialog_get_response_label (alert, response));
  g_assert_nonnull (button);
  g_set_object (&scenario->previous, dialog);
  ++scenario->step;
  g_signal_emit_by_name (button, "clicked");
  return G_SOURCE_CONTINUE;
}

static void
application_lifecycle (gconstpointer data)
{
  if (!requires_display (TRUE))
    return;
  gboolean demo = GPOINTER_TO_INT (data) == 1;
  gboolean default_directory = GPOINTER_TO_INT (data) == 2;
  if (g_test_subprocess ())
    {
      const gchar *root = g_getenv ("MESH_TEST_APPLICATION_DATA");
      g_assert_nonnull (root);
      LifecycleScenario lifecycle = { .default_directory = default_directory };
      DemoScenario scenario = { 0 };
      if (demo)
        g_timeout_add (50, application_demo_step, &scenario);
      else
        g_timeout_add (50, application_lifecycle_step, &lifecycle);
      gchar *arguments[] = { "meshmc", "--dir", (gchar *) root, demo ? "--launch=fixture" : NULL, NULL };
      g_assert_cmpint (mesh_application_run (g_strv_length (arguments), arguments), ==, 0);
      if (demo)
        g_assert_cmpuint (scenario.step, ==, 3);
      else
        g_assert_true (lifecycle.preferences);
      g_clear_object (&scenario.previous);
      return;
    }

  g_autoptr (GError) error = NULL;
  g_autofree gchar *sandbox = g_dir_make_tmp ("meshmc-application-lifecycle-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *root = default_directory ? g_build_filename (sandbox, "MeshMC", NULL)
                                             : g_strdup (sandbox);
  put (root, "meshmc.cfg", "ApplicationsMenuEntry=false\nProxyType=None\n");
  put (root, "MeshMC-0.log", "previous log");
  put (root, "instances/fixture/instance.cfg", "InstanceType=OneSix\nname=Fixture\n");
  put (root, "instances/fixture/mmc-pack.json",
       "{\"formatVersion\":1,\"components\":[{\"uid\":\"net.minecraft\",\"version\":\"1.20.1\",\"important\":true}]}");
  g_auto (GStrv) env = g_get_environ ();
  env = g_environ_setenv (env, "MESH_TEST_APPLICATION_DATA", root, TRUE);
  env = g_environ_setenv (env, "XDG_DATA_HOME", sandbox, TRUE);
  env = g_environ_setenv (env, "GSETTINGS_BACKEND", "memory", TRUE);
  g_test_trap_subprocess_with_envp (NULL, (const gchar *const *) env, 10 * G_TIME_SPAN_SECOND, 0);
  g_test_trap_assert_passed ();
  g_autofree gchar *old_log = g_build_filename (root, "MeshMC-1.log", NULL);
  g_autofree gchar *contents = NULL;
  g_assert_true (g_file_get_contents (old_log, &contents, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (contents, ==, "previous log");
  g_autofree gchar *groups = g_build_filename (root, "instances", "instgroups.json", NULL);
  g_assert_true (g_file_test (groups, G_FILE_TEST_IS_REGULAR));
  g_assert_true (mesh_fs_remove (sandbox, &error));
  g_assert_no_error (error);
}

static void
adaptive_page_navigation (void)
{
  if (!requires_display (TRUE))
    return;
  MeshPageSpec pages[] = {
    { .id = "first", .title = "First", .content = gtk_label_new ("One") },
    { .id = "second", .title = "Second", .content = gtk_label_new ("Two") },
  };
  GtkWindow *window = mesh_page_dialog_new (NULL, "Preferences", NULL, pages, G_N_ELEMENTS (pages), "first");
  gtk_window_set_default_size (window, 440, 450);
  gtk_window_present (window);
  settle_window_layout ();
  AdwNavigationSplitView *split = ADW_NAVIGATION_SPLIT_VIEW (
      find_widget (GTK_WIDGET (window), ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL));
  g_assert_nonnull (split);
  g_assert_true (adw_navigation_split_view_get_collapsed (split));
  g_assert_true (adw_navigation_split_view_get_show_content (split));
  AdwNavigationPage *detail = adw_navigation_split_view_get_content (split);
  g_assert_cmpstr (adw_navigation_page_get_title (detail), ==, "First");
  adw_navigation_split_view_set_show_content (split, FALSE);
  mesh_page_container_refresh (mesh_page_dialog_container (window));
  g_assert_false (adw_navigation_split_view_get_show_content (split));
  GtkListBox *sidebar = GTK_LIST_BOX (find_widget (GTK_WIDGET (window), GTK_TYPE_LIST_BOX, "pageList"));
  g_signal_emit_by_name (sidebar, "row-activated", gtk_list_box_get_row_at_index (sidebar, 1));
  g_assert_true (adw_navigation_split_view_get_show_content (split));
  g_assert_cmpstr (adw_navigation_page_get_title (detail), ==, "Second");
  settle_window_layout ();
  activate_titlebar_close (window);
}

static gint
pane_axis_length (GtkPaned *paned)
{
  GtkWidget *widget = GTK_WIDGET (paned);
  return gtk_orientable_get_orientation (GTK_ORIENTABLE (paned)) == GTK_ORIENTATION_HORIZONTAL
             ? gtk_widget_get_width (widget)
             : gtk_widget_get_height (widget);
}

static void
adaptive_catalog_panes (void)
{
  if (!requires_display (TRUE))
    return;
  const gint widths[] = { 440, 850 };
  for (guint i = 0; i < G_N_ELEMENTS (widths); ++i)
    {
      GtkWindow *window = GTK_WINDOW (gtk_window_new ());
      g_autoptr (GListStore) projects = g_list_store_new (MESH_TYPE_CONTENT_PROJECT);
      MeshPackCatalogControls catalog = mesh_pack_catalog_controls_new (G_LIST_MODEL (projects), NULL, NULL, "InstanceUiTest|", "test", TRUE, TRUE);
      GtkPaned *paned = GTK_PANED (find_widget (catalog.widget, GTK_TYPE_PANED, NULL));
      g_assert_nonnull (paned);
      gtk_window_set_child (window, catalog.widget);
      gtk_window_set_default_size (window, widths[i], 450);
      gtk_window_present (window);
      settle_window_layout ();
      GtkOrientation expected = i == 0 ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL;
      g_assert_cmpint (gtk_orientable_get_orientation (GTK_ORIENTABLE (paned)), ==, expected);
      g_assert_cmpint (ABS (pane_axis_length (paned) / 2 - gtk_paned_get_position (paned)), <=, 2);
      graphene_rect_t results_bounds, description_bounds;
      g_assert_true (gtk_widget_compute_bounds (catalog.scroll, GTK_WIDGET (paned), &results_bounds));
      g_assert_true (gtk_widget_compute_bounds (catalog.details, GTK_WIDGET (paned), &description_bounds));
      if (expected == GTK_ORIENTATION_VERTICAL)
        g_assert_cmpfloat (description_bounds.origin.y, >=, results_bounds.origin.y + results_bounds.size.height);
      else
        g_assert_cmpfloat (description_bounds.origin.x, >=, results_bounds.origin.x + results_bounds.size.width);
      gtk_window_destroy (window);
    }
}

static void
preferences_compact_width (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  g_autoptr (MeshJavaInstallList) runtimes = mesh_java_install_list_new (settings, NULL, NULL);
  MeshPageSpec pages[] = {
    mesh_launcher_page_new (settings, ".", NULL, NULL),
    mesh_minecraft_page_new (settings),
    mesh_java_page_new (settings, runtimes, NULL, NULL, NULL, 8192),
    mesh_custom_commands_page_new (settings),
    mesh_proxy_page_new (settings, NULL, NULL),
    mesh_external_tools_page_new (settings),
    mesh_paste_ee_page_new (settings),
  };
  GtkWindow *window = mesh_page_dialog_new (NULL, "Preferences", NULL, pages, G_N_ELEMENTS (pages), NULL);
  gtk_window_set_default_size (window, 400, 470);
  gtk_window_present (window);
  settle_window_layout ();
  GtkWidget *container = mesh_page_dialog_container (window);
  AdwNavigationSplitView *split = ADW_NAVIGATION_SPLIT_VIEW (find_widget (container, ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL));
  g_assert_nonnull (split);
  g_assert_true (adw_navigation_split_view_get_collapsed (split));
  g_assert_false (adw_navigation_split_view_get_show_content (split));
  gint available = gtk_widget_get_width (container);
  AdwNavigationPage *detail = adw_navigation_split_view_get_content (split);
  for (guint i = 0; i < G_N_ELEMENTS (pages); ++i)
    {
      g_test_message ("Measuring Preferences page %s at %d px", pages[i].id, available);
      g_assert_true (mesh_page_container_select (container, pages[i].id));
      g_assert_true (adw_navigation_split_view_get_show_content (split));
      g_assert_cmpstr (adw_navigation_page_get_title (detail), ==, pages[i].title);
      gint width;
      gtk_widget_measure (GTK_WIDGET (detail), GTK_ORIENTATION_HORIZONTAL, -1, &width, NULL, NULL, NULL);
      g_assert_cmpint (width, <=, available);
      settle_window_layout ();
    }
  g_assert_true (mesh_page_container_select (container, "java-settings"));
  GtkWidget *java = gtk_stack_get_visible_child (GTK_STACK (find_widget (GTK_WIDGET (detail), GTK_TYPE_STACK, NULL)));
  GtkWidget *browse = find_button (java, "Browse…");
  GtkWidget *detect = find_button (java, "Detect Java…");
  GtkWidget *test = find_button (java, "Test Java");
  g_assert_nonnull (browse);
  g_assert_nonnull (detect);
  g_assert_nonnull (test);
  GtkWidget *actions = gtk_widget_get_parent (browse);
  g_assert_true (ADW_IS_WRAP_BOX (actions));
  g_assert_true (gtk_widget_get_parent (detect) == actions);
  g_assert_true (gtk_widget_get_parent (test) == actions);
  g_assert_cmpint (adw_wrap_box_get_child_spacing (ADW_WRAP_BOX (actions)), ==, 12);
  settle_window_layout ();
  GtkWidget *arguments = NULL;
  for (GtkWidget *row = find_widget (java, ADW_TYPE_ENTRY_ROW, NULL); row; row = gtk_widget_get_next_sibling (row))
    if (ADW_IS_ENTRY_ROW (row) && g_str_equal (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (row)), "JVM arguments:"))
      {
        arguments = row;
        break;
      }
  g_assert_nonnull (arguments);
  graphene_rect_t field_bounds, action_bounds;
  g_assert_true (gtk_widget_compute_bounds (arguments, java, &field_bounds));
  g_assert_true (gtk_widget_compute_bounds (actions, java, &action_bounds));
  g_assert_cmpfloat (action_bounds.origin.y - graphene_rect_get_y (&field_bounds) - field_bounds.size.height, >=, 11.0f);
  GtkStack *java_tabs = GTK_STACK (gtk_widget_get_ancestor (actions, GTK_TYPE_STACK));
  g_assert_nonnull (java_tabs);
  gtk_stack_set_visible_child_name (java_tabs, "installations");
  settle_window_layout ();
  gint width;
  gtk_widget_measure (GTK_WIDGET (detail), GTK_ORIENTATION_HORIZONTAL, -1, &width, NULL, NULL, NULL);
  g_assert_cmpint (width, <=, available);
  gtk_window_destroy (window);
}

static void
adaptive_page_navigation_large_text (void)
{
  if (!requires_display (TRUE))
    return;
  GtkSettings *settings = gtk_settings_get_default ();
  g_autoptr (GtkWidget) label = g_object_ref_sink (gtk_label_new ("Fixture"));
  gint normal_height, large_height;
  pango_layout_get_pixel_size (gtk_label_get_layout (GTK_LABEL (label)), NULL, &normal_height);
  g_autofree gchar *original_font = NULL;
  g_object_get (settings, "gtk-font-name", &original_font, NULL);
  g_autoptr (PangoFontDescription) font = pango_font_description_from_string (original_font);
  gint size = pango_font_description_get_size (font) * 3 / 2;
  if (pango_font_description_get_size_is_absolute (font))
    pango_font_description_set_absolute_size (font, size);
  else
    pango_font_description_set_size (font, size);
  g_autofree gchar *large_font = pango_font_description_to_string (font);
  g_object_set (settings, "gtk-font-name", large_font, NULL);
  g_autoptr (GtkWidget) large_label = g_object_ref_sink (gtk_label_new ("Fixture"));
  pango_layout_get_pixel_size (gtk_label_get_layout (GTK_LABEL (large_label)), NULL, &large_height);
  g_assert_cmpint (large_height, >, normal_height);
  adaptive_page_navigation ();
  g_object_set (settings, "gtk-font-name", original_font, NULL);
}

static void
icon_theme_collision (void)
{
  if (!requires_display (FALSE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-icon-theme-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "Fixture/index.theme",
       "[Icon Theme]\nName=Fixture\nComment=MeshMC test fixture\nDirectories=48x48/apps\n"
       "[48x48/apps]\nSize=48\nType=Fixed\n");
  /* Use PNG so icon lookup works even when GTK has no SVG loader. */
  const guint8 pixels[48 * 48 * 3] = { 0 };
  g_autoptr (GBytes) rgb = g_bytes_new_static (pixels, sizeof pixels);
  g_autoptr (GdkTexture) texture = gdk_memory_texture_new (48, 48, GDK_MEMORY_R8G8B8, rgb, 48 * 3);
  g_autoptr (GBytes) png = gdk_texture_save_to_png_bytes (texture);
  g_autofree gchar *expected_logo = g_build_filename (root, "Fixture", "48x48", "apps", "fabricmc.png", NULL);
  g_autofree gchar *expected_folder = g_build_filename (root, "Fixture", "48x48", "apps", "folder-open-symbolic.symbolic.png", NULL);
  mesh_fs_write (expected_logo, png, &error);
  g_assert_no_error (error);
  mesh_fs_write (expected_folder, png, &error);
  g_assert_no_error (error);
  g_autoptr (GtkIconTheme) desktop = gtk_icon_theme_new ();
  gtk_icon_theme_set_search_path (desktop, (const gchar *const[]){ root, NULL });
  gtk_icon_theme_set_theme_name (desktop, "Fixture");
  g_assert_true (gtk_icon_theme_has_icon (desktop, "fabricmc"));
  g_autoptr (GtkIconPaintable) themed_logo = gtk_icon_theme_lookup_icon (
      desktop, "fabricmc", NULL, 48, 1, GTK_TEXT_DIR_NONE, 0);
  g_autoptr (GFile) themed_file = gtk_icon_paintable_get_file (themed_logo);
  g_assert_nonnull (themed_file);
  g_autofree gchar *themed_uri = g_file_get_uri (themed_file);
  g_autofree gchar *expected_logo_uri = g_filename_to_uri (expected_logo, NULL, NULL);
  g_assert_cmpstr (themed_uri, ==, expected_logo_uri);

  g_autoptr (MeshThemeManager) themes = mesh_theme_manager_new_for_icon_theme (desktop);
  g_autoptr (GIcon) logo = mesh_theme_manager_icon (themes, "fabricmc");
  g_assert_true (G_IS_FILE_ICON (logo));
  GFile *bundled = g_file_icon_get_file (G_FILE_ICON (logo));
  g_assert_true (g_file_has_uri_scheme (bundled, "resource"));
  g_assert_true (g_file_query_exists (bundled, NULL));
  g_autoptr (GdkPaintable) folder = mesh_theme_manager_lookup_icon (themes, "viewfolder", 48, 1);
  g_assert_true (GTK_IS_ICON_PAINTABLE (folder));
  g_autoptr (GFile) folder_file = gtk_icon_paintable_get_file (GTK_ICON_PAINTABLE (folder));
  g_assert_nonnull (folder_file);
  g_autofree gchar *folder_uri = g_file_get_uri (folder_file);
  g_autofree gchar *expected_folder_uri = g_filename_to_uri (expected_folder, NULL, NULL);
  g_assert_cmpstr (folder_uri, ==, expected_folder_uri);

  g_autofree gchar *icons_dir = g_build_filename (root, "icons", NULL);
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icons_dir, NULL, desktop, NULL, &error);
  g_assert_no_error (error);
  g_autoptr (GdkPaintable) instance_icon = mesh_icon_list_lookup (icons, "fabricmc", 48, 1);
  g_assert_true (MESH_IS_FILE_ICON (instance_icon));

  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
instance_window_width (void)
{
  if (!requires_display (FALSE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-instance-width-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/test/instance.cfg", "InstanceType=OneSix\nname=Fixture\n");
  put (root, "instances/test/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "test");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));
  g_autoptr (GtkApplication) app = GTK_APPLICATION (adw_application_new ("org.gnome.gitlab.msduman.MeshMC.Tests.InstanceSize", G_APPLICATION_NON_UNIQUE));
  gboolean registered = g_application_register (G_APPLICATION (app), NULL, &error);
  g_assert_no_error (error);
  g_assert_true (registered);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  g_autoptr (MeshJavaInstallList) runtimes = mesh_java_install_list_new (settings, NULL, NULL);
  MeshServices services = { .gtk = app, .settings = settings, .instances = instances, .runtimes = runtimes, .ram = 16384 };
  GtkWindow *window = mesh_instance_window_new (NULL, &services, instance);
  GtkWidget *content = adw_application_window_get_content (ADW_APPLICATION_WINDOW (window));
  AdwNavigationSplitView *split = ADW_NAVIGATION_SPLIT_VIEW (find_widget (content, ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL));
  g_assert_nonnull (split);
  g_assert_true (mesh_instance_window_select (window, "settings"));
  gint width = 0, height = 0;
  gtk_widget_measure (content, GTK_ORIENTATION_VERTICAL, 850, &height, NULL, NULL, NULL);
  g_assert_cmpint (height, <=, 470);
  gtk_widget_measure (content, GTK_ORIENTATION_HORIZONTAL, -1, &width, NULL, NULL, NULL);
  g_assert_cmpint (width, <=, 651);
  adw_navigation_split_view_set_collapsed (split, TRUE);
  gtk_widget_measure (content, GTK_ORIENTATION_VERTICAL, 400, &height, NULL, NULL, NULL);
  g_assert_cmpint (height, <=, 470);
  gtk_widget_measure (content, GTK_ORIENTATION_HORIZONTAL, -1, &width, NULL, NULL, NULL);
  g_assert_cmpint (width, <=, 400);
  gtk_window_destroy (window);

#ifdef __APPLE__
  if (g_getenv ("MESHMC_TEST_PRESENT_WINDOWS"))
#endif
    {
      const gint sizes[] = { 850, 400 };
      for (guint i = 0; i < G_N_ELEMENTS (sizes); ++i)
        {
          /* Request the initial size before mapping so this also works without a window manager. */
          window = mesh_instance_window_new (NULL, &services, instance);
          g_assert_true (mesh_instance_window_select (window, "settings"));
          gtk_window_set_default_size (window, sizes[i], 470);
          gtk_window_present (window);
          settle_window_layout ();
          content = adw_application_window_get_content (ADW_APPLICATION_WINDOW (window));
          split = ADW_NAVIGATION_SPLIT_VIEW (find_widget (content, ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL));
          g_assert_nonnull (split);
          gint available = gtk_widget_get_width (content);
          gint available_height = gtk_widget_get_height (content);
          g_test_message ("Requested %d×470, allocated %d×%d", sizes[i], available, available_height);
          gboolean compact = adw_application_window_get_current_breakpoint (ADW_APPLICATION_WINDOW (window)) != NULL;
          if (available <= 650)
            g_assert_true (compact);
          g_assert_cmpint (adw_navigation_split_view_get_collapsed (split), ==, compact);
          AdwNavigationPage *detail = adw_navigation_split_view_get_content (split);
          AdwToolbarView *toolbar = ADW_TOOLBAR_VIEW (adw_navigation_page_get_child (detail));
          GtkWidget *body = adw_toolbar_view_get_content (toolbar);
          g_assert_cmpint (gtk_widget_get_margin_start (body), ==, compact ? 6 : 12);
          g_assert_cmpint (gtk_widget_get_margin_end (body), ==, compact ? 6 : 12);
          GtkStack *pages = GTK_STACK (find_widget (body, GTK_TYPE_STACK, NULL));
          g_assert_nonnull (pages);
          g_assert_cmpint (gtk_stack_get_hhomogeneous (pages), ==, !compact);
          const gchar *const controls[] = { "instance-window-launch", "instance-window-launch-offline" };
          for (guint j = 0; j < G_N_ELEMENTS (controls); ++j)
            {
              AdwButtonContent *button = ADW_BUTTON_CONTENT (find_widget (GTK_WIDGET (toolbar), ADW_TYPE_BUTTON_CONTENT, controls[j]));
              g_assert_nonnull (button);
              g_assert_cmpint (*adw_button_content_get_label (button) == '\0', ==, compact);
              g_assert_true (gtk_widget_get_mapped (GTK_WIDGET (button)));
            }
          gtk_widget_measure (content, GTK_ORIENTATION_HORIZONTAL, -1, &width, NULL, NULL, NULL);
          g_assert_cmpint (width, <=, available);
          if (compact)
            g_assert_cmpint (width, <=, 390);
          gtk_widget_measure (content, GTK_ORIENTATION_VERTICAL, available, &height, NULL, NULL, NULL);
          g_assert_cmpint (height, <=, available_height);
          g_assert_true (g_action_group_has_action (G_ACTION_GROUP (window), "help"));
          g_assert_true (gtk_widget_activate_action (GTK_WIDGET (window), "win.close", NULL));
          iterate ();
        }
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
version_and_log (void)
{
  if (!requires_display (FALSE))
    return;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-instance-ui-XXXXXX", NULL);
  g_assert_nonnull (root);
  put (root, "instances/test/instance.cfg", "InstanceType=OneSix\nname=Fixture\nlastLaunchTime=1780000000000\n");
  put (root, "instances/test/mmc-pack.json", "{\"formatVersion\":1,\"components\":["
                                             "{\"uid\":\"net.minecraft\",\"important\":true},"
                                             "{\"uid\":\"net.fabricmc.fabric-loader\",\"version\":\"0.16.0\"}]}");
  put (root, "instances/test/patches/net.minecraft.json",
       "{\"uid\":\"net.minecraft\",\"name\":\"Minecraft\",\"version\":\"1.20.1\",\"type\":\"release\"}");
  put (root, "instances/test/.minecraft/logs/latest.log", "[main/INFO]: previous launch\n");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "test");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  GdkDisplay *display = gdk_display_get_default ();
  g_autoptr (MeshThemeManager) themes = mesh_theme_manager_new (display);
  if (gtk_icon_theme_has_icon (gtk_icon_theme_get_for_display (display), "folder-open-symbolic"))
    {
      g_autoptr (GIcon) folder = mesh_theme_manager_icon (themes, "viewfolder");
      g_assert_true (G_IS_THEMED_ICON (folder));
      g_assert_cmpstr (g_themed_icon_get_names (G_THEMED_ICON (folder))[0], ==, "folder-open-symbolic");
    }
  g_autoptr (MeshMetaSource) meta_source = mesh_meta_source_new (NULL, NULL, NULL, NULL, NULL);
  g_autoptr (MeshMetaIndex) metadata = mesh_meta_index_new (meta_source);
  MeshMinecraftInstance *game = MESH_MINECRAFT_INSTANCE (instance);
  MeshPageSpec version = mesh_version_page_new (game, settings, metadata, NULL, themes, NULL, NULL);
  g_autoptr (GtkWidget) page = g_object_ref_sink (version.content);
  GtkPopover *actions = assert_action_bar (page, "versionToolBar");
  GtkWidget *toolbar = find_widget (page, GTK_TYPE_BOX, "versionToolBar");
  GtkWindow *window = NULL;
  if (g_getenv ("MESHMC_TEST_PRESENT_WINDOWS"))
    {
      window = GTK_WINDOW (adw_window_new ());
      gtk_window_set_default_size (window, 740, 620);
      adw_window_set_content (ADW_WINDOW (window), page);
      gtk_window_present (window);
      iterate ();
      g_assert_true (gtk_widget_get_mapped (toolbar));
      gtk_popover_popup (actions);
      iterate ();
      g_assert_true (gtk_widget_get_mapped (GTK_WIDGET (actions)));
    }

  GtkListView *list = GTK_LIST_VIEW (find_widget (page, GTK_TYPE_LIST_VIEW, NULL));
  GtkSingleSelection *selection = GTK_SINGLE_SELECTION (gtk_list_view_get_model (list));
  gtk_single_selection_set_selected (selection, 1);
  GtkWidget *neo = NULL;
  guint loader_buttons = 0;
  const gchar *const loader_actions[] = {
    "version-page.forge",
    "version-page.neoforge",
    "version-page.fabric",
    "version-page.quilt",
    "version-page.liteloader",
    NULL,
  };
  const gchar *const loader_files[] = { "forge.png", "neoforged.svg", "fabricmc.svg", "quiltmc.svg", "liteloader.png" };
  GtkWidget *commands = gtk_scrolled_window_get_child (GTK_SCROLLED_WINDOW (gtk_popover_get_child (actions)));
  if (GTK_IS_VIEWPORT (commands))
    commands = gtk_viewport_get_child (GTK_VIEWPORT (commands));
  for (GtkWidget *button = gtk_widget_get_first_child (commands); button; button = gtk_widget_get_next_sibling (button))
    {
      const gchar *action = GTK_IS_ACTIONABLE (button) ? gtk_actionable_get_action_name (GTK_ACTIONABLE (button)) : NULL;
      for (guint i = 0; action && loader_actions[i]; ++i)
        if (g_str_equal (action, loader_actions[i]))
          {
            ++loader_buttons;
            GtkImage *image = GTK_IMAGE (find_widget (button, GTK_TYPE_IMAGE, NULL));
            g_assert_nonnull (image);
            GIcon *icon = gtk_image_get_gicon (image);
            g_assert_true (G_IS_FILE_ICON (icon));
            GFile *file = g_file_icon_get_file (G_FILE_ICON (icon));
            g_autofree gchar *basename = g_file_get_basename (file);
            g_assert_cmpstr (basename, ==, loader_files[i]);
            g_assert_true (g_file_has_uri_scheme (file, "resource"));
            g_assert_true (g_file_query_exists (file, NULL));
          }
      if (g_strcmp0 (action, "version-page.neoforge") == 0)
        neo = button;
    }
  g_assert_cmpuint (loader_buttons, ==, 5);
  g_assert_nonnull (neo);
  g_assert_false (gtk_widget_is_sensitive (neo));
  g_assert_true (gtk_widget_activate_action (page, "version-page.up", NULL));
  g_assert_cmpuint (gtk_single_selection_get_selected (selection), ==, 0);
  g_assert_true (gtk_widget_activate_action (page, "version-page.down", NULL));
  g_assert_cmpuint (gtk_single_selection_get_selected (selection), ==, 1);
  MeshPackProfile *profile = mesh_minecraft_instance_profile (game);
  g_autoptr (MeshComponent) component = g_list_model_get_item (mesh_pack_profile_model (profile), 1);
  g_assert_cmpstr (mesh_component_uid (component), ==, "net.fabricmc.fabric-loader");
  if (window)
    {
      gtk_popover_popdown (actions);
      settle_window_layout ();
      gtk_window_destroy (window);
      iterate ();
    }

  MeshPageSpec log = mesh_log_page_new (instance, settings, NULL, NULL, NULL);
  g_autoptr (GtkWidget) log_page = g_object_ref_sink (log.content);
  g_assert_true (log.should_display (log_page));
  MeshLogModel *model = mesh_log_view_model (gtk_widget_get_first_child (log_page));
  g_assert_nonnull (model);
  g_autofree gchar *history = mesh_log_model_to_text (model);
  g_assert_nonnull (strstr (history, "previous launch"));
  mesh_log_model_clear (model);
  g_assert_true (log.should_display (log_page));

  MeshModFolder *mods = mesh_minecraft_instance_mods (game, MESH_MINECRAFT_MODS);
  g_assert_nonnull (mods);
  MeshPageSpec mods_page = mesh_mod_folder_page_new (instance, mods, settings, "mods", "Loader mods", "Loader-mods",
                                                     MESH_CONTENT_MOD, metadata, NULL, NULL);
  MeshPageSpec worlds_page = mesh_world_list_page_new (instance, mesh_minecraft_instance_worlds (game, NULL),
                                                       settings, metadata, NULL, NULL, NULL, NULL);
  MeshPageSpec servers = mesh_servers_page_new (instance, NULL, NULL);
  g_autofree gchar *shots = g_build_filename (root, "screenshots", NULL);
  MeshPageSpec screenshots = mesh_screenshots_page_new (shots, NULL);
  GtkWidget *tool_pages[] = { mods_page.content, worlds_page.content, servers.content, screenshots.content };
  const gchar *toolbar_names[] = { "actionsToolbar", "worldToolBar", "serversToolBar", "screenshotsToolBar" };
  for (guint i = 0; i < G_N_ELEMENTS (tool_pages); ++i)
    {
      g_autoptr (GtkWidget) widget = g_object_ref_sink (tool_pages[i]);
      assert_action_bar (widget, toolbar_names[i]);
    }
  g_assert_true (mesh_fs_remove (root, NULL));
}

typedef struct
{
  gboolean finished;
  gchar *icon;
} Chosen;

static void
icon_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  Chosen *chosen = data;
  g_autoptr (GError) error = NULL;
  chosen->icon = mesh_icon_picker_dialog_finish (result, &error);
  g_assert_no_error (error);
  chosen->finished = TRUE;
}

static void
instance_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  MeshInstanceTask **task = data;
  g_autoptr (GError) error = NULL;
  *task = mesh_new_instance_dialog_finish (result, &error);
  g_assert_no_error (error);
}

static void
new_instance_compact_width (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-new-instance-width-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autofree gchar *primary = g_strdup (mesh_instance_list_primary (instances));
  g_autofree gchar *long_root = g_build_filename (root, "a-long-folder-for-additional-instances-that-must-not-grow-the-window", "another-long-directory-component-with-extra-words", NULL);
  g_assert_true (mesh_fs_ensure_directory (long_root, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_instance_list_set_roots (instances, primary, (const gchar *[]){ long_root, NULL }, &error));
  g_assert_no_error (error);
  g_autofree gchar *icons_path = g_build_filename (root, "icons", NULL);
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icons_path, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  mesh_settings_register_key (settings, "LastUsedInstDirForNewInstance", g_variant_new_string (long_root));
  g_autoptr (MeshMetaSource) source = mesh_meta_source_new (root, NULL, NULL, NULL, NULL);
  g_autoptr (MeshMetaIndex) metadata = mesh_meta_index_new (source);
  g_autoptr (MeshMetaVersionList) versions = mesh_meta_index_get (metadata, "net.minecraft");
  g_autofree gchar *version = g_strnfill (96, 'v');
  g_autofree gchar *sha = g_strnfill (64, 'a');
  g_autofree gchar *listing = g_strdup_printf ("{\"formatVersion\":1,\"uid\":\"net.minecraft\",\"name\":\"Minecraft\",\"versions\":["
                                               "{\"version\":\"%s\",\"releaseTime\":\"2026-11-01T00:00:00Z\",\"type\":\"release\","
                                               "\"recommended\":true,\"sha256\":\"%s\"}]}",
                                               version, sha);
  put (root, "net.minecraft/index.json", listing);
  g_assert_true (mesh_meta_entity_load_local (mesh_meta_version_list_entity (versions), &error));
  g_assert_no_error (error);

  const gint widths[] = { 670, 400 };
  for (guint i = 0; i < G_N_ELEMENTS (widths); ++i)
    {
      GtkWindow *window = mesh_new_instance_dialog_new (NULL, instances, icons, settings, "Example");
      MeshPageSpec vanilla = mesh_vanilla_page_new (window, metadata);
      mesh_new_instance_dialog_add_page (window, &vanilla);
      gtk_window_set_default_size (window, widths[i], 510);
      mesh_new_instance_dialog_choose (window, "vanilla", NULL, NULL);
      settle_window_layout ();

      GtkWidget *content = adw_window_get_content (ADW_WINDOW (window));
      gint minimum, available = gtk_widget_get_width (content);
      gtk_widget_measure (content, GTK_ORIENTATION_HORIZONTAL, -1, &minimum, NULL, NULL, NULL);
      g_test_message ("New Instance requested %d px, minimum %d px, allocated %d px", widths[i], minimum, available);
      g_assert_cmpint (minimum, <=, available);
      g_assert_cmpint (available, <=, widths[i] + 1);
      GtkWidget *table = find_widget (vanilla.content, GTK_TYPE_COLUMN_VIEW, NULL);
      g_assert_nonnull (table);
      g_assert_true (gtk_widget_get_mapped (table));
      GtkDropDown *folder = GTK_DROP_DOWN (find_widget (content, GTK_TYPE_DROP_DOWN, NULL));
      g_assert_nonnull (folder);
      g_assert_cmpstr (gtk_string_object_get_string (GTK_STRING_OBJECT (gtk_drop_down_get_selected_item (folder))), ==, long_root);
      gtk_window_close (window);
      iterate ();
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
new_instance_and_icons (void)
{
  if (!requires_display (TRUE))
    return;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-new-instance-ui-XXXXXX", NULL);
  g_assert_nonnull (root);
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autofree gchar *icons_path = g_build_filename (root, "icons", NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icons_path, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autoptr (GdkPixbuf) image = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 16, 16);
  gdk_pixbuf_fill (image, 0xee2211ff);
  g_autofree gchar *source = g_build_filename (root, "fixture.png", NULL);
  g_assert_true (gdk_pixbuf_save (image, source, "png", &error, NULL));
  g_assert_true (mesh_icon_list_install (icons, source, "fixture", &error));
  g_assert_no_error (error);

  GtkWindow *window = mesh_new_instance_dialog_new (NULL, instances, icons, NULL, NULL);
  MeshPageSpec import = mesh_import_page_new (window);
  mesh_new_instance_dialog_add_page (window, &import);
  g_autoptr (GListStore) projects = g_list_store_new (MESH_TYPE_CONTENT_PROJECT);
  MeshPackCatalogControls catalog =
      mesh_pack_catalog_controls_new (G_LIST_MODEL (projects), NULL, NULL, "InstanceUiTest|", "test", TRUE, TRUE);
  g_assert_cmpstr (gtk_search_entry_get_placeholder_text (catalog.search), ==, "Search Modpacks");
  MeshPageSpec pack = { .id = "pack", .title = "Packs", .content = catalog.widget };
  mesh_new_instance_dialog_add_page (window, &pack);
  GtkWidget *wide = gtk_label_new ("");
  gtk_widget_set_size_request (wide, 1000, 640);
  MeshPageSpec other = { .id = "wide", .title = "Wide", .content = wide };
  mesh_new_instance_dialog_add_page (window, &other);
  g_autoptr (MeshInstanceTask) import_task = NULL;
  mesh_new_instance_dialog_choose (window, "import", instance_chosen, &import_task);
  iterate ();
  g_assert_true (gtk_widget_get_mapped (import.content));
  g_assert_false (gtk_widget_get_mapped (wide));
  g_assert_cmpint (gtk_widget_get_width (GTK_WIDGET (window)), <, 1000);
  g_assert_cmpint (gtk_widget_get_height (GTK_WIDGET (window)), <, 640);

  GtkListBox *sidebar = GTK_LIST_BOX (find_widget (GTK_WIDGET (window), GTK_TYPE_LIST_BOX, "pageList"));
  g_assert_nonnull (sidebar);
  mesh_new_instance_dialog_suggest (window, "Suggested instance", NULL);
  GtkWidget *name = find_widget (GTK_WIDGET (window), GTK_TYPE_ENTRY, NULL);
  g_assert_nonnull (name);
  g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (name)), ==, "Suggested instance");
  g_assert_true (gtk_widget_grab_focus (name));
  g_assert_false (gtk_editable_get_selection_bounds (GTK_EDITABLE (name), NULL, NULL));
  gtk_list_box_select_row (sidebar, gtk_list_box_get_row_at_index (sidebar, 1));
  GtkPaned *panes = GTK_PANED (find_widget (pack.content, GTK_TYPE_PANED, NULL));
  g_assert_nonnull (panes);
  gint length = 0;
  for (guint i = 0; i < 60; ++i)
    {
      iterate ();
      length = pane_axis_length (panes);
      if (length > 0 && ABS (length / 2 - gtk_paned_get_position (panes)) <= 2)
        break;
      g_usleep (10000);
    }
  g_assert_cmpint (length, >, 0);
  g_assert_cmpint (ABS (length / 2 - gtk_paned_get_position (panes)), <=, 2);
  gtk_list_box_select_row (sidebar, gtk_list_box_get_row_at_index (sidebar, 0));
  iterate ();

  Chosen chosen = { 0 };
  mesh_icon_picker_dialog_choose (import.content, icons, NULL, "fixture", NULL, icon_chosen, &chosen);
  iterate ();
  AdwDialog *visible = adw_window_get_visible_dialog (ADW_WINDOW (window));
  g_assert_true (ADW_IS_ALERT_DIALOG (visible));
  g_autoptr (AdwDialog) dialog = g_object_ref (visible);
  GtkWidget *grid = find_widget (GTK_WIDGET (dialog), GTK_TYPE_GRID_VIEW, NULL);
  g_assert_nonnull (grid);
  GtkSingleSelection *selection = GTK_SINGLE_SELECTION (gtk_grid_view_get_model (GTK_GRID_VIEW (grid)));
  MeshIcon *selected = gtk_single_selection_get_selected_item (selection);
  g_assert_nonnull (selected);
  g_assert_cmpstr (mesh_icon_key (selected), ==, "fixture");
  g_signal_emit_by_name (grid, "activate", gtk_single_selection_get_selected (selection));
  /* The result can arrive before the icon picker has finished closing. */
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while ((!chosen.finished || gtk_widget_get_mapped (GTK_WIDGET (dialog))) &&
         g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_true (chosen.finished);
  g_assert_false (gtk_widget_get_mapped (GTK_WIDGET (dialog)));
  g_assert_cmpstr (chosen.icon, ==, "fixture");
  g_free (chosen.icon);
  g_autofree gchar *archive = g_build_filename (root, "Local fixture.ZIP", NULL);
  g_autoptr (GBytes) config = g_bytes_new_static ("InstanceType=OneSix\n", sizeof ("InstanceType=OneSix\n") - 1);
  const MeshZipEntry entry = { .name = "instance.cfg", .contents = config };
  g_assert_true (mesh_zip_write (archive, &entry, 1, NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  mesh_import_page_set_url (import.content, archive);
  iterate ();
  GtkWidget *accept = find_button (GTK_WIDGET (window), "Create");
  g_assert_nonnull (accept);
  g_assert_true (gtk_widget_is_sensitive (accept));
  g_signal_emit_by_name (accept, "clicked");
  iterate ();
  g_assert_nonnull (import_task);
  g_assert_cmpstr (mesh_instance_task_options (import_task)->name, ==, "Local fixture");
  g_assert_true (mesh_fs_remove (root, NULL));
}

static void
wait_for_response (AdwAlertDialog *dialog, const gchar *response)
{
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while (!adw_alert_dialog_get_response_enabled (dialog, response) && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_true (adw_alert_dialog_get_response_enabled (dialog, response));
}

static gboolean
click_label (GtkWidget *root, const gchar *label)
{
  GtkWidget *button = find_button (root, label);
  if (!button)
    return FALSE;
  g_signal_emit_by_name (button, "clicked");
  return TRUE;
}

typedef struct
{
  MeshTask parent;
} ProgressFixture;
typedef MeshTaskClass ProgressFixtureClass;
G_DEFINE_TYPE (ProgressFixture, progress_fixture, MESH_TYPE_TASK)

static void
progress_fixture_init (ProgressFixture *fixture)
{
  (void) fixture;
}

static void
progress_fixture_execute (MeshTask *task)
{
  mesh_task_set_status (task, "Downloading files");
  mesh_task_set_details (task, "1 of 4");
  mesh_task_set_progress (task, 1, 4);
}

static gboolean
progress_fixture_abort (MeshTask *task)
{
  mesh_task_aborted (task);
  return TRUE;
}

static void
progress_fixture_class_init (ProgressFixtureClass *klass)
{
  klass->execute = progress_fixture_execute;
  klass->abort = progress_fixture_abort;
}

static void
cancel_pack_resolution (MeshTask *progress, const gchar *status, GCancellable *cancel)
{
  (void) progress;
  if (g_strcmp0 (status, "Resolving mod IDs...") == 0)
    g_cancellable_cancel (cancel);
}

static void
cancelled_pack_install (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *id = mesh_instance_list_run_finish (MESH_INSTANCE_LIST (source), result, &error);
  g_assert_null (id);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
  g_main_loop_quit (data);
}

static void
curseforge_abort_during_resolution (void)
{
  const gchar manifest[] =
      "{\"manifestType\":\"minecraftModpack\",\"manifestVersion\":1,\"name\":\"Abort Fixture\","
      "\"minecraft\":{\"version\":\"1.20.1\",\"modLoaders\":[]},"
      "\"files\":[{\"projectID\":1,\"fileID\":1,\"required\":true}]}";
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-curseforge-abort-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *archive = g_build_filename (root, "pack.zip", NULL);
  g_autoptr (GBytes) metadata = g_bytes_new_static (manifest, sizeof manifest - 1);
  const MeshZipEntry entry = { .name = "manifest.json", .contents = metadata };
  g_assert_true (mesh_zip_write (archive, &entry, 1, NULL, NULL, NULL, &error));
  g_assert_no_error (error);

  g_autoptr (MeshInstanceList) instances = instances_new (root);
  const MeshInstanceImportOptions import = { .source = archive };
  g_autoptr (MeshInstanceTask) task = mesh_instance_import_task_new (&import);
  const MeshInstanceTaskOptions options = { .name = "Abort Fixture" };
  mesh_instance_task_configure (task, &options);
  g_autoptr (MeshTask) progress = g_object_new (progress_fixture_get_type (), NULL);
  g_assert_true (mesh_task_start (progress));
  mesh_pack_set_progress_task (task, progress);
  GCancellable *cancel = mesh_task_cancellable (progress);
  g_signal_connect (progress, "status", G_CALLBACK (cancel_pack_resolution), cancel);
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  mesh_instance_list_run_async (instances, task, cancel, cancelled_pack_install, loop);
  g_main_loop_run (loop);
  g_assert_true (g_cancellable_is_cancelled (cancel));
  mesh_task_aborted (progress);

  const gchar *stage = mesh_instance_task_options (task)->staging_path;
  g_assert_nonnull (stage);
  g_assert_false (g_file_test (stage, G_FILE_TEST_EXISTS));
  g_assert_cmpuint (g_list_model_get_n_items (mesh_instance_list_model (instances)), ==, 0);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
progress_cancelled (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GError) error = NULL;
  g_assert_false (mesh_progress_dialog_run_finish (result, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
  *(gboolean *) data = TRUE;
}

static void
progress_dialog_layout (void)
{
  if (!requires_display (TRUE))
    return;
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 800, 650);
  gtk_window_present (window);
  g_autoptr (MeshTask) task = g_object_new (progress_fixture_get_type (), NULL);
  g_assert_true (mesh_task_start (task));
  MeshTaskStepProgress step = {
    .id = "mod-1",
    .status = "test-mod.jar",
    .details = "1024 bytes of 2048 bytes",
    .state = MESH_TASK_RUNNING,
    .current = 1024,
    .total = 2048,
  };
  mesh_task_update_step (task, &step);
  gboolean cancelled = FALSE;
  mesh_progress_dialog_run_async (GTK_WIDGET (window), task, "Stop", NULL, progress_cancelled, &cancelled);
  iterate ();
  AdwDialog *dialog = adw_window_get_visible_dialog (ADW_WINDOW (window));
  g_assert_nonnull (dialog);
  g_assert_cmpstr (adw_dialog_get_title (dialog), ==, "Please wait...");
  g_assert_false (adw_dialog_close (dialog));
  g_assert_null (adw_dialog_get_default_widget (dialog));
  GtkWidget *root = adw_dialog_get_child (dialog);
  gint64 deadline = g_get_monotonic_time () + 2 * G_USEC_PER_SEC;
  while (gtk_widget_get_width (root) == 0 && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_cmpint (gtk_widget_get_width (root), >=, 480);
  GtkLabel *status = GTK_LABEL (find_widget (adw_toolbar_view_get_content (ADW_TOOLBAR_VIEW (root)), GTK_TYPE_LABEL, NULL));
  g_assert_cmpstr (gtk_label_get_text (status), ==, "Downloading files");
  GtkWidget *details = gtk_widget_get_next_sibling (GTK_WIDGET (status));
  g_assert_cmpstr (gtk_label_get_text (GTK_LABEL (details)), ==, "1 of 4");
  g_assert_cmpint (gtk_orientable_get_orientation (GTK_ORIENTABLE (gtk_widget_get_parent (details))), ==, GTK_ORIENTATION_HORIZONTAL);
  GtkProgressBar *overall = GTK_PROGRESS_BAR (find_widget (root, GTK_TYPE_PROGRESS_BAR, NULL));
  g_assert_cmpfloat (gtk_progress_bar_get_fraction (overall), ==, 0.25);
  GtkWidget *scroll = find_widget (root, GTK_TYPE_SCROLLED_WINDOW, NULL);
  g_assert_true (gtk_widget_get_visible (scroll));
  g_assert_true (gtk_scrolled_window_get_has_frame (GTK_SCROLLED_WINDOW (scroll)));
  GtkProgressBar *file = GTK_PROGRESS_BAR (find_widget (scroll, GTK_TYPE_PROGRESS_BAR, NULL));
  g_assert_cmpfloat (gtk_progress_bar_get_fraction (file), ==, 0.5);
  step.total = -1;
  mesh_task_update_step (task, &step);
  g_assert_false (gtk_progress_bar_get_show_text (file));
  step.state = MESH_TASK_SUCCEEDED;
  mesh_task_update_step (task, &step);
  g_assert_null (find_widget (scroll, GTK_TYPE_PROGRESS_BAR, NULL));
  g_assert_true (gtk_widget_get_visible (scroll));
  g_assert_true (click_label (GTK_WIDGET (dialog), "Stop"));
  iterate ();
  g_assert_true (cancelled);
  gtk_window_destroy (window);
  iterate ();
}

static gboolean
install_prompt_fixture (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  mesh_pack_report_progress (task, "Preparing modpack", "Checking files", 2, 3);
  const gchar *paths[] = { "mods/embedded.jar", "mods/external.jar (example.invalid)", NULL };
  const MeshPackPrompt trust = { .untrusted = paths };
  if (!mesh_pack_prompt (task, &trust, cancel, error))
    return FALSE;
  const MeshBlockedMod file = { "diagonalwallfix-1.0.0-forge-1.20.1.jar", "1365258", "7107048" };
  const MeshPackPrompt manual = { .blocked = &file, .blocked_count = 1, .downloads = data };
  if (!mesh_pack_prompt (task, &manual, cancel, error))
    return FALSE;
  return mesh_instance_task_write_config (task, "OneSix", MESH_INSTANCE_CONFIG_NONE, error);
}

static void
installed_fixture (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GError) error = NULL;
  *(gchar **) data = mesh_gui_run_instance_task_finish (result, &error);
  g_assert_no_error (error);
}

static AdwAlertDialog *
wait_for_alert (GtkWindow *window, const gchar *title)
{
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  do
    {
      iterate ();
      AdwDialog *dialog = adw_window_get_visible_dialog (ADW_WINDOW (window));
      if (ADW_IS_ALERT_DIALOG (dialog) && g_strcmp0 (adw_alert_dialog_get_heading (ADW_ALERT_DIALOG (dialog)), title) == 0)
        return ADW_ALERT_DIALOG (dialog);
      g_usleep (10000);
    }
  while (g_get_monotonic_time () < deadline);
  g_error ("Expected alert: %s", title);
}

static void
assert_log_contains (GtkTextBuffer *buffer, const gchar *expected)
{
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  do
    {
      iterate ();
      GtkTextIter start, end;
      gtk_text_buffer_get_bounds (buffer, &start, &end);
      g_autofree gchar *text = gtk_text_buffer_get_text (buffer, &start, &end, FALSE);
      if (strstr (text, expected))
        return;
      g_usleep (10000);
    }
  while (g_get_monotonic_time () < deadline);
  g_error ("Expected text in log: %s", expected);
}

static void
select_log_file (GtkDropDown *files, const gchar *name)
{
  GListModel *choices = gtk_drop_down_get_model (files);
  for (guint i = 0; i < g_list_model_get_n_items (choices); i++)
    {
      g_autoptr (GtkStringObject) choice = g_list_model_get_item (choices, i);
      if (g_str_equal (gtk_string_object_get_string (choice), name))
        {
          gtk_drop_down_set_selected (files, i);
          return;
        }
    }
  g_error ("Expected log file: %s", name);
}

static gboolean
match_instance_log (const gchar *relative, gpointer data)
{
  return mesh_instance_matches_log_path (data, relative);
}

static void
other_logs_read_and_delete (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-other-logs-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "latest.log", "first launch output");
  put (root, "broken.log.gz", "invalid compressed file");
  g_autoptr (GBytes) contents = g_bytes_new_static ("archived log", strlen ("archived log"));
  g_autoptr (GBytes) compressed = mesh_gzip_compress (contents, &error);
  g_assert_no_error (error);
  g_assert_nonnull (compressed);
  g_autofree gchar *archive = g_build_filename (root, "archive.log.gz", NULL);
  g_assert_true (mesh_fs_write (archive, compressed, &error));
  g_assert_no_error (error);

  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  put (root, "instances/demo/instance.cfg", "InstanceType=OneSix\nname=Demo\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  g_assert_nonnull (instance);
  MeshPageSpec spec = mesh_other_logs_page_new (root, match_instance_log, g_object_ref (instance), g_object_unref, settings, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 560, 420);
  adw_window_set_content (ADW_WINDOW (window), spec.content);
  gtk_window_present (window);
  spec.opened (spec.content);
  GtkDropDown *files = GTK_DROP_DOWN (find_widget (spec.content, GTK_TYPE_DROP_DOWN, NULL));
  GtkWidget *log = find_widget (spec.content, GTK_TYPE_TEXT_VIEW, NULL);
  g_assert_nonnull (files);
  g_assert_nonnull (log);
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (GTK_TEXT_VIEW (log));
  g_assert_false (gtk_widget_get_sensitive (find_button (spec.content, "Copy")));

  select_log_file (files, "archive.log.gz");
  assert_log_contains (buffer, "archived log");
  select_log_file (files, "broken.log.gz");
  assert_log_contains (buffer, "is not readable");
  select_log_file (files, "latest.log");
  assert_log_contains (buffer, "first launch output");
  put (root, "latest.log", "new launch output");
  g_assert_true (click_label (spec.content, "Reload"));
  assert_log_contains (buffer, "new launch output");
  g_assert_true (gtk_widget_get_sensitive (find_button (spec.content, "Copy")));

  select_log_file (files, "archive.log.gz");
  g_assert_true (click_label (spec.content, "Delete"));
  AdwAlertDialog *dialog = wait_for_alert (window, "Delete");
  g_assert_cmpstr (adw_alert_dialog_get_default_response (dialog), ==, "cancel");
  g_assert_true (click_label (GTK_WIDGET (dialog), "No"));
  settle_window_layout ();
  g_assert_true (g_file_test (archive, G_FILE_TEST_IS_REGULAR));
  g_assert_true (click_label (spec.content, "Delete"));
  dialog = wait_for_alert (window, "Delete");
  g_assert_true (click_label (GTK_WIDGET (dialog), "Yes"));
  settle_window_layout ();
  g_assert_false (g_file_test (archive, G_FILE_TEST_EXISTS));

  GListModel *choices = gtk_drop_down_get_model (files);
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while (g_list_model_get_n_items (choices) != 2 && g_get_monotonic_time () < deadline)
    {
      iterate ();
      choices = gtk_drop_down_get_model (files);
      g_usleep (10000);
    }
  g_assert_cmpuint (g_list_model_get_n_items (choices), ==, 2);
  g_assert_true (click_label (spec.content, "Clean"));
  dialog = wait_for_alert (window, "Clean up");
  g_assert_true (click_label (GTK_WIDGET (dialog), "OK"));
  settle_window_layout ();
  g_autofree gchar *latest = g_build_filename (root, "latest.log", NULL);
  g_autofree gchar *broken = g_build_filename (root, "broken.log.gz", NULL);
  g_assert_false (g_file_test (latest, G_FILE_TEST_EXISTS));
  g_assert_false (g_file_test (broken, G_FILE_TEST_EXISTS));
  spec.closed (spec.content);
  gtk_window_destroy (window);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

typedef struct
{
  MeshInstance *instance;
  guint calls;
} ServerLaunch;

static void
join_test_server (MeshInstance *instance, gboolean online, MeshQuickPlayTarget *target, gpointer data)
{
  ServerLaunch *launch = data;
  ++launch->calls;
  g_assert_true (instance == launch->instance);
  g_assert_true (online);
  g_assert_cmpstr (mesh_quick_play_address (target), ==, "demo.example.test");
  g_assert_cmpuint (mesh_quick_play_port (target), ==, 25570);
}

static GtkEditable *
server_field (GtkWidget *page, const gchar *label_text)
{
  GtkWidget *entry = find_widget (page, GTK_TYPE_ENTRY, NULL);
  g_assert_nonnull (entry);
  GtkWidget *grid = gtk_widget_get_ancestor (entry, GTK_TYPE_GRID);
  for (GtkWidget *child = gtk_widget_get_first_child (grid); child; child = gtk_widget_get_next_sibling (child))
    if (GTK_IS_LABEL (child) && g_str_equal (gtk_label_get_text (GTK_LABEL (child)), label_text))
      return GTK_EDITABLE (gtk_label_get_mnemonic_widget (GTK_LABEL (child)));
  g_error ("Missing server field '%s'", label_text);
}

static GtkSingleSelection *
server_selection (GtkWidget *page)
{
  GtkWidget *table = find_widget (page, GTK_TYPE_COLUMN_VIEW, NULL);
  g_assert_nonnull (table);
  return GTK_SINGLE_SELECTION (gtk_column_view_get_model (GTK_COLUMN_VIEW (table)));
}

static void
servers_edit_and_reload (void)
{
  if (!requires_display (FALSE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-servers-edit-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/demo/instance.cfg", "InstanceType=OneSix\nname=Demo\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  g_assert_nonnull (instance);
  ServerLaunch launch = { .instance = instance };
  MeshPageSpec spec = mesh_servers_page_new (instance, join_test_server, &launch);
  g_autoptr (GtkWidget) page = g_object_ref_sink (spec.content);
  spec.opened (page);
  GtkSingleSelection *selection = server_selection (page);
  GtkEditable *name = server_field (page, "Name");
  GtkEditable *address = server_field (page, "Address");
  GtkDropDown *resources = GTK_DROP_DOWN (find_widget (page, GTK_TYPE_DROP_DOWN, NULL));
  g_assert_nonnull (resources);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (selection)), ==, 0);
  g_assert_false (gtk_widget_is_sensitive (GTK_WIDGET (address)));

  g_assert_true (gtk_widget_activate_action (page, "server-page.add", NULL));
  gtk_editable_set_text (name, "  First server  ");
  gtk_editable_set_text (address, "first.example.test");
  gtk_drop_down_set_selected (resources, 1);
  g_assert_true (gtk_widget_activate_action (page, "server-page.add", NULL));
  gtk_editable_set_text (name, "Demo server");
  gtk_editable_set_text (address, "demo.example.test:25570");
  gtk_drop_down_set_selected (resources, 2);
  g_assert_true (gtk_widget_activate_action (page, "server-page.up", NULL));
  g_assert_cmpuint (gtk_single_selection_get_selected (selection), ==, 0);
  g_assert_true (gtk_widget_activate_action (page, "server-page.join", NULL));
  g_assert_cmpuint (launch.calls, ==, 1);
  spec.closed (page);

  MeshPageSpec reload = mesh_servers_page_new (instance, NULL, NULL);
  g_autoptr (GtkWidget) reloaded = g_object_ref_sink (reload.content);
  reload.opened (reloaded);
  GtkSingleSelection *loaded = server_selection (reloaded);
  GtkEditable *loaded_name = server_field (reloaded, "Name");
  GtkEditable *loaded_address = server_field (reloaded, "Address");
  GtkDropDown *loaded_resources = GTK_DROP_DOWN (find_widget (reloaded, GTK_TYPE_DROP_DOWN, NULL));
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (loaded)), ==, 2);
  gtk_single_selection_set_selected (loaded, 0);
  g_assert_cmpstr (gtk_editable_get_text (loaded_address), ==, "demo.example.test:25570");
  g_assert_cmpuint (gtk_drop_down_get_selected (loaded_resources), ==, 2);
  g_assert_true (gtk_widget_activate_action (reloaded, "server-page.down", NULL));
  gtk_single_selection_set_selected (loaded, 0);
  g_assert_cmpstr (gtk_editable_get_text (loaded_name), ==, "First server");
  g_assert_cmpuint (gtk_drop_down_get_selected (loaded_resources), ==, 1);
  g_assert_true (gtk_widget_activate_action (reloaded, "server-page.remove", NULL));
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (loaded)), ==, 1);
  g_assert_true (reload.apply (reloaded, &error));
  g_assert_no_error (error);
  reload.closed (reloaded);
  spec.opened (page);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (selection)), ==, 1);
  gtk_single_selection_set_selected (selection, 0);
  g_assert_cmpstr (gtk_editable_get_text (address), ==, "demo.example.test:25570");
  mesh_instance_set_running (instance, TRUE);
  g_assert_false (gtk_widget_is_sensitive (GTK_WIDGET (address)));
  g_assert_true (gtk_widget_activate_action (page, "server-page.join", NULL));
  g_assert_cmpuint (launch.calls, ==, 1);
  mesh_instance_set_running (instance, FALSE);
  g_assert_true (gtk_widget_is_sensitive (GTK_WIDGET (address)));
  spec.closed (page);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static GtkCheckButton *
find_check (GtkWidget *root, const gchar *label)
{
  if (GTK_IS_CHECK_BUTTON (root) && g_strcmp0 (gtk_check_button_get_label (GTK_CHECK_BUTTON (root)), label) == 0)
    return GTK_CHECK_BUTTON (root);
  for (GtkWidget *child = gtk_widget_get_first_child (root); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkCheckButton *check = find_check (child, label);
      if (check)
        return check;
    }
  return NULL;
}

#ifdef MESH_MODPLATFORM_HTTP
static void
wait_for_catalog_items (GListModel *model, guint count)
{
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while (g_list_model_get_n_items (model) != count && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, count);
}

static GtkSingleSelection *
catalog_selection (GtkWidget *page)
{
  GtkWidget *list = find_widget (page, GTK_TYPE_LIST_VIEW, NULL);
  g_assert_nonnull (list);
  GtkSelectionModel *model = gtk_list_view_get_model (GTK_LIST_VIEW (list));
  g_assert_true (GTK_IS_SINGLE_SELECTION (model));
  return GTK_SINGLE_SELECTION (model);
}

static void
technic_catalog_reply (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) data;
  const gchar *body;
  if (g_str_has_suffix (path, "/trending"))
    body = "{\"modpacks\":[{\"name\":\"Vanilla\",\"slug\":\"vanilla\"},{\"name\":\"Workshop\",\"slug\":\"workshop\"}]}";
  else if (g_str_has_suffix (path, "/search"))
    {
      g_assert_cmpstr (g_hash_table_lookup (query, "q"), ==, "Solder & mods");
      body = "{\"modpacks\":[{\"name\":\"Workshop\",\"slug\":\"workshop\"}]}";
    }
  else if (g_str_has_suffix (path, "/solder/modpack/workshop"))
    body = "{\"recommended\":\"1.0\",\"latest\":\"2.0\",\"builds\":[\"1.0\",\"2.0\"]}";
  else if (g_str_has_suffix (path, "/modpack/workshop"))
    body = "{\"name\":\"workshop\",\"displayName\":\"Workshop\",\"solder\":\"https://example.test/solder/\","
           "\"minecraft\":\"1.12.2\",\"version\":\"2.0\",\"user\":\"Workshop Author\","
           "\"description\":\"A test modpack\",\"platformUrl\":\"https://example.test/workshop\"}";
  else
    g_error ("Unexpected Technic request: %s", path);
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC, body, strlen (body));
}

static void
technic_catalog_install_selection (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  soup_server_add_handler (server, NULL, technic_catalog_reply, NULL, NULL);
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_signal_connect (session, "request-queued", G_CALLBACK (route_local_request), base);
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-technic-page-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autofree gchar *icons_path = g_build_filename (root, "icons", NULL);
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icons_path, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  GtkWindow *window = mesh_new_instance_dialog_new (NULL, instances, icons, NULL, NULL);
  MeshPageSpec page = mesh_technic_page_new (window, session, NULL);
  mesh_new_instance_dialog_add_page (window, &page);
  g_autoptr (MeshInstanceTask) task = NULL;
  mesh_new_instance_dialog_choose (window, page.id, instance_chosen, &task);
  GtkSingleSelection *selection = catalog_selection (page.content);
  wait_for_catalog_items (G_LIST_MODEL (selection), 1);
  GtkWidget *search = find_widget (page.content, GTK_TYPE_SEARCH_ENTRY, NULL);
  g_assert_nonnull (search);
  gtk_editable_set_text (GTK_EDITABLE (search), "Solder & mods");
  g_signal_emit_by_name (search, "activate");
  wait_for_catalog_items (G_LIST_MODEL (selection), 1);
  gtk_single_selection_set_selected (selection, 0);
  GtkDropDown *versions = GTK_DROP_DOWN (find_widget (page.content, GTK_TYPE_DROP_DOWN, NULL));
  g_assert_nonnull (versions);
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while ((!gtk_drop_down_get_model (versions) || g_list_model_get_n_items (gtk_drop_down_get_model (versions)) != 2) &&
         g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_nonnull (gtk_drop_down_get_model (versions));
  g_assert_cmpuint (g_list_model_get_n_items (gtk_drop_down_get_model (versions)), ==, 2);
  GtkStringObject *recommended = gtk_drop_down_get_selected_item (versions);
  g_assert_nonnull (recommended);
  g_assert_cmpstr (gtk_string_object_get_string (recommended), ==, "1.0");
  gtk_drop_down_set_selected (versions, 0);
  GtkWidget *accept = find_button (GTK_WIDGET (window), "Create");
  g_assert_nonnull (accept);
  g_assert_true (gtk_widget_is_sensitive (accept));
  g_signal_emit_by_name (accept, "clicked");
  iterate ();
  g_assert_nonnull (task);
  g_assert_cmpstr (mesh_instance_task_options (task)->name, ==, "Workshop 2.0");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static gboolean
route_ftb_catalog (GSignalInvocationHint *hint, guint count, const GValue *values, gpointer data)
{
  (void) hint;
  g_assert_cmpuint (count, ==, 2);
  SoupMessage *message = g_value_get_object (&values[1]);
  g_assert_nonnull (strstr (g_uri_get_path (soup_message_get_uri (message)), "/static/"));
  route_local_request (NULL, message, data);
  return TRUE;
}

static void
legacy_catalog_reply (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) query;
  (void) data;
  const gchar *body;
  if (g_str_has_suffix (path, "/modpacks.xml"))
    body = "<modpacks><modpack name=\"Zed Pack\" version=\"1.2\" oldVersions=\"1.0;1.1\" mcVersion=\"1.12.2\" dir=\"zed\" url=\"pack.zip\"/>"
           "<modpack name=\"Alpha Pack\" version=\"2.0\" mcVersion=\"1.7.10\" dir=\"alpha\" url=\"pack.zip\"/></modpacks>";
  else if (g_str_has_suffix (path, "/thirdparty.xml"))
    body = "<modpacks/>";
  else if (g_str_has_suffix (path, "/testcode.xml"))
    body = "<modpacks><modpack name=\"Private Pack\" version=\"1.2\" oldVersions=\"1.0\" mcVersion=\"1.7.10\" dir=\"hidden\" url=\"private.zip\"/></modpacks>";
  else
    g_error ("Unexpected FTB request: %s", path);
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "application/xml", SOUP_MEMORY_STATIC, body, strlen (body));
}

static void
legacy_catalog_private_codes (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  soup_server_add_handler (server, NULL, legacy_catalog_reply, NULL, NULL);
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  guint signal = g_signal_lookup ("request-queued", G_OBJECT_TYPE (session));
  g_assert_cmpuint (signal, !=, 0);
  /* The legacy catalogue downloader creates its own worker sessions. */
  gulong route = g_signal_add_emission_hook (signal, 0, route_ftb_catalog, base, NULL);
  g_assert_cmpuint (route, !=, 0);

  g_autofree gchar *root = g_dir_make_tmp ("meshmc-ftb-legacy-page-XXXXXX", &error);
  g_assert_no_error (error);
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autofree gchar *icons_path = g_build_filename (root, "icons", NULL);
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icons_path, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  GtkWindow *window = mesh_new_instance_dialog_new (NULL, instances, icons, NULL, NULL);
  MeshPageSpec page = mesh_ftb_legacy_page_new (window, root, session, NULL);
  mesh_new_instance_dialog_add_page (window, &page);
  gtk_window_set_default_size (window, 640, 480);
  mesh_new_instance_dialog_choose (window, page.id, NULL, NULL);
  GtkWidget *switcher = find_widget (page.content, GTK_TYPE_STACK_SWITCHER, NULL);
  g_assert_nonnull (switcher);
  GtkStack *tabs = gtk_stack_switcher_get_stack (GTK_STACK_SWITCHER (switcher));
  GtkSingleSelection *public = catalog_selection (gtk_stack_get_child_by_name (tabs, "public"));
  wait_for_catalog_items (G_LIST_MODEL (public), 2);
  GtkDropDown *sort = GTK_DROP_DOWN (find_widget (page.content, GTK_TYPE_DROP_DOWN, NULL));
  g_assert_nonnull (sort);
  gtk_drop_down_set_selected (sort, 1);
  g_autoptr (MeshContentProject) first = g_list_model_get_item (G_LIST_MODEL (public), 0);
  g_assert_cmpstr (mesh_content_project_info (first)->name, ==, "Alpha Pack");

  gtk_stack_set_visible_child_name (tabs, "private");
  GtkWidget *private = gtk_stack_get_child_by_name (tabs, "private");
  GtkSingleSelection *packs = catalog_selection (private);
  GtkWidget *remove = find_button (private, "Remove selected pack");
  g_assert_nonnull (remove);
  g_assert_false (gtk_widget_is_sensitive (remove));
  g_assert_true (click_label (private, "Add pack"));
  AdwAlertDialog *alert = wait_for_alert (window, "Add FTB pack");
  gtk_editable_set_text (GTK_EDITABLE (adw_alert_dialog_get_extra_child (alert)), "  testcode  ");
  g_assert_true (click_label (GTK_WIDGET (alert), "OK"));
  wait_for_catalog_items (G_LIST_MODEL (packs), 1);
  gtk_single_selection_set_selected (packs, 0);
  gtk_window_set_default_size (window, 640, 400);
  settle_window_layout ();
  GtkWidget *content = adw_window_get_content (ADW_WINDOW (window));
  gint available = gtk_widget_get_height (content);
  gint minimum;
  gtk_widget_measure (content, GTK_ORIENTATION_VERTICAL, gtk_widget_get_width (content), &minimum, NULL, NULL, NULL);
  g_test_message ("FTB Legacy minimum height %d px, allocated %d px", minimum, available);
  g_assert_cmpint (minimum, <=, available);
  g_assert_cmpint (available, <=, 401);
  g_assert_true (gtk_widget_is_sensitive (remove));
  GtkDropDown *versions = GTK_DROP_DOWN (find_widget (private, GTK_TYPE_DROP_DOWN, NULL));
  g_assert_nonnull (versions);
  g_assert_cmpuint (g_list_model_get_n_items (gtk_drop_down_get_model (versions)), ==, 2);
  g_autofree gchar *codes = g_build_filename (root, "private_packs.txt", NULL);
  g_autofree gchar *saved = NULL;
  g_assert_true (g_file_get_contents (codes, &saved, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (g_strstrip (saved), ==, "testcode");
  g_signal_emit_by_name (remove, "clicked");
  alert = wait_for_alert (window, "Remove pack");
  g_assert_true (click_label (GTK_WIDGET (alert), "No"));
  settle_window_layout ();
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (packs)), ==, 1);
  g_signal_emit_by_name (remove, "clicked");
  alert = wait_for_alert (window, "Remove pack");
  g_assert_true (click_label (GTK_WIDGET (alert), "Yes"));
  wait_for_catalog_items (G_LIST_MODEL (packs), 0);
  g_assert_false (gtk_widget_is_sensitive (remove));
  g_clear_pointer (&saved, g_free);
  g_assert_true (g_file_get_contents (codes, &saved, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (g_strstrip (saved), ==, "");
  gtk_window_close (window);
  iterate ();
  g_signal_remove_emission_hook (signal, route);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}
#endif

static void
managed_pack_local_preflight (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-managed-local-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/demo/instance.cfg", "InstanceType=OneSix\nname=Local pack\nPackProvider=modrinth\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  put (root, "instances/demo/.minecraft/options.txt", "user data");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  MeshPageSpec page = mesh_managed_pack_page_new (instance, instances, NULL, NULL, NULL, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 720, 510);
  adw_window_set_content (ADW_WINDOW (window), page.content);
  gtk_window_present (window);
  g_assert_true (page.should_display (page.content));
  page.opened (page.content);
  GtkWidget *entry = find_widget (page.content, GTK_TYPE_ENTRY, NULL);
  GtkWidget *update = find_button (page.content, "Update Pack");
  g_assert_nonnull (entry);
  g_assert_nonnull (update);
  g_assert_true (gtk_widget_is_visible (gtk_widget_get_parent (entry)));
  const gchar *const urls[] = { "", "file:///pack.mrpack", "  https://example.test/pack.mrpack  ", "https://example.test/pack.mrpack" };
  const gchar *const expected[] = { "No URL", "Invalid URL", "Instance is running", "Pack file list unavailable" };
  for (guint i = 0; i < G_N_ELEMENTS (urls); ++i)
    {
      mesh_instance_set_running (instance, i == 2);
      gtk_editable_set_text (GTK_EDITABLE (entry), urls[i]);
      g_signal_emit_by_name (update, "clicked");
      AdwAlertDialog *alert = wait_for_alert (window, expected[i]);
      g_assert_true (click_label (GTK_WIDGET (alert), i == 3 ? "No" : "OK"));
      settle_window_layout ();
    }
  gtk_window_destroy (window);
  g_autoptr (MeshInstanceList) reloaded = instances_new (root);
  g_autoptr (MeshInstance) saved = mesh_instance_list_find (reloaded, "demo");
  g_autofree gchar *saved_url = mesh_instance_pack_field (saved, "PackUpdateUrl");
  g_assert_cmpstr (saved_url, ==, "https://example.test/pack.mrpack");
  g_autofree gchar *options = g_build_filename (mesh_instance_path (saved, MESH_INSTANCE_GAME_ROOT), "options.txt", NULL);
  g_autofree gchar *contents = NULL;
  g_assert_true (g_file_get_contents (options, &contents, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (contents, ==, "user data");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

#ifdef MESH_MODPLATFORM_HTTP
static void
managed_versions_reply (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) query;
  guint *calls = data;
  g_assert_cmpstr (path, ==, "/v2/project/demo/version");
  const gchar *versions =
      "[{\"id\":\"next\",\"name\":\"Next release\",\"version_number\":\"2.0\",\"version_type\":\"release\","
      "\"game_versions\":[\"1.21.1\"],\"changelog\":\"## New release\",\"files\":[{\"url\":\"https://example.test/next.mrpack\",\"filename\":\"next.mrpack\"}]},"
      "{\"id\":\"installed\",\"name\":\"Current release\",\"version_number\":\"1.0\",\"version_type\":\"release\","
      "\"files\":[{\"url\":\"https://example.test/installed.mrpack\",\"filename\":\"installed.mrpack\"}]},"
      "{\"id\":\"unavailable\",\"name\":\"Missing archive\",\"version_number\":\"0.9\"}]";
  const gchar *body = (*calls)++ == 0 ? "[]" : versions;
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "application/json", SOUP_MEMORY_STATIC, body, strlen (body));
}

static void
managed_pack_catalog_retry (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autoptr (SoupServer) server = soup_server_new (NULL, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  guint calls = 0;
  soup_server_add_handler (server, NULL, managed_versions_reply, &calls, NULL);
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autoptr (SoupSession) session = soup_session_new ();
  g_signal_connect (session, "request-queued", G_CALLBACK (route_local_request), base);
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-managed-catalog-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/demo/instance.cfg",
       "InstanceType=OneSix\nname=Pack 1.0\nPackProvider=modrinth\nPackId=demo\nPackVersionId=installed\nPackVersionLabel=1.0\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  MeshPageSpec page = mesh_managed_pack_page_new (instance, instances, session, NULL, NULL, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 720, 510);
  adw_window_set_content (ADW_WINDOW (window), page.content);
  gtk_window_present (window);
  g_assert_true (page.should_display (page.content));
  page.opened (page.content);
  GtkWidget *reload = find_button (page.content, "Reload page");
  g_assert_nonnull (reload);
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while (!gtk_widget_get_visible (reload) && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_true (gtk_widget_get_visible (reload));
  g_assert_cmpuint (calls, ==, 1);
  gint minimum_height = 0;
  gtk_widget_measure (GTK_WIDGET (window), GTK_ORIENTATION_VERTICAL, -1, &minimum_height, NULL, NULL, NULL);
  g_assert_cmpint (minimum_height, <=, 313);
  GtkWidget *update = find_button (page.content, "Cannot update!");
  g_assert_nonnull (update);
  g_assert_false (gtk_widget_is_sensitive (update));
  g_signal_emit_by_name (reload, "clicked");
  GtkDropDown *versions = GTK_DROP_DOWN (find_widget (page.content, GTK_TYPE_DROP_DOWN, NULL));
  g_assert_nonnull (versions);
  deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while ((!gtk_drop_down_get_model (versions) || g_list_model_get_n_items (gtk_drop_down_get_model (versions)) != 3) &&
         g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_cmpuint (calls, ==, 2);
  g_assert_false (gtk_widget_get_visible (reload));
  gtk_window_set_default_size (window, 400, 313);
  settle_window_layout ();
  gtk_widget_measure (GTK_WIDGET (window), GTK_ORIENTATION_VERTICAL, -1, &minimum_height, NULL, NULL, NULL);
  g_assert_cmpint (minimum_height, <=, 313);
  GListModel *model = gtk_drop_down_get_model (versions);
  g_assert_nonnull (model);
  g_assert_cmpuint (g_list_model_get_n_items (model), ==, 3);
  g_autoptr (GtkStringObject) current = g_list_model_get_item (model, 1);
  g_assert_true (g_str_has_suffix (gtk_string_object_get_string (current), " (Current)"));
  g_assert_cmpuint (gtk_drop_down_get_selected (versions), ==, 0);
  g_assert_true (gtk_widget_is_sensitive (update));
  gtk_drop_down_set_selected (versions, 2);
  g_assert_false (gtk_widget_is_sensitive (update));
  gtk_drop_down_set_selected (versions, 0);
  g_assert_true (gtk_widget_is_sensitive (update));
  g_signal_emit_by_name (update, "clicked");
  AdwAlertDialog *confirm = wait_for_alert (window, "Pack file list unavailable");
  g_assert_true (click_label (GTK_WIDGET (confirm), "No"));
  settle_window_layout ();
  g_assert_cmpuint (calls, ==, 2);
  g_assert_false (mesh_instance_is_applying_pack_update (instance));
  gtk_window_destroy (window);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}
#endif

static void
pack_export_options (gconstpointer data)
{
  if (!requires_display (TRUE))
    return;
  gboolean modrinth = GPOINTER_TO_INT (data);
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-pack-dialog-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/demo/instance.cfg", "InstanceType=OneSix\nname=Demo\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  put (root, "instances/demo/.minecraft/options.txt", "settings");
  put (root, "instances/demo/.minecraft/logs/latest.log", "private log");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  GtkWindow *window = mesh_export_pack_dialog_new (NULL, MESH_MINECRAFT_INSTANCE (instance), modrinth);
  gtk_window_present (window);
  settle_window_layout ();
  GtkWidget *ok = find_button (GTK_WIDGET (window), "OK");
  g_assert_nonnull (ok);
  GtkGrid *fields = GTK_GRID (find_widget (GTK_WIDGET (window), GTK_TYPE_GRID, NULL));
  g_assert_nonnull (fields);
  GtkEditable *name = GTK_EDITABLE (gtk_grid_get_child_at (fields, 1, 0));
  GtkEditable *version = GTK_EDITABLE (gtk_grid_get_child_at (fields, 1, 1));
  gtk_editable_set_text (name, "Export fixture");
  gtk_editable_set_text (version, "   ");
  g_assert_false (gtk_widget_is_sensitive (ok));
  gtk_editable_set_text (version, "2.0");
  g_assert_true (gtk_widget_is_sensitive (ok));
  GtkCheckButton *optional = find_check (GTK_WIDGET (window), "Mark disabled files as optional");
  g_assert_nonnull (optional);
  gtk_check_button_set_active (optional, TRUE);
  GtkCheckButton *options = find_check (GTK_WIDGET (window), "options.txt");
  g_assert_nonnull (options);
  g_assert_true (gtk_check_button_get_active (options));
  gtk_check_button_set_active (options, FALSE);
  g_assert_null (find_check (GTK_WIDGET (window), "logs"));

  if (modrinth)
    {
      GtkWidget *summary = find_widget (gtk_grid_get_child_at (fields, 1, 2), GTK_TYPE_TEXT_VIEW, NULL);
      g_assert_nonnull (summary);
      gtk_text_buffer_set_text (gtk_text_view_get_buffer (GTK_TEXT_VIEW (summary)), "An export summary", -1);
      g_assert_null (find_check (GTK_WIDGET (window), "Recommended Memory:"));
    }
  else
    {
      GtkEditable *author = GTK_EDITABLE (gtk_grid_get_child_at (fields, 1, 2));
      gtk_editable_set_text (author, "Pack team");
      GtkCheckButton *memory = find_check (GTK_WIDGET (window), "Recommended Memory:");
      GtkWidget *spin = find_widget (GTK_WIDGET (window), GTK_TYPE_SPIN_BUTTON, NULL);
      g_assert_nonnull (memory);
      g_assert_nonnull (spin);
      g_assert_false (gtk_widget_is_sensitive (spin));
      gtk_check_button_set_active (memory, TRUE);
      g_assert_true (gtk_widget_is_sensitive (spin));
      gtk_spin_button_set_value (GTK_SPIN_BUTTON (spin), 4096);
    }
  gtk_window_close (window);
  g_autoptr (MeshInstanceList) reloaded = instances_new (root);
  g_autoptr (MeshInstance) saved = mesh_instance_list_find (reloaded, "demo");
  g_autofree gchar *saved_name = mesh_instance_setting_string (saved, "ExportName", NULL);
  g_autofree gchar *saved_version = mesh_instance_setting_string (saved, "ExportVersion", NULL);
  g_assert_cmpstr (saved_name, ==, "Export fixture");
  g_assert_cmpstr (saved_version, ==, "2.0");
  g_assert_true (mesh_instance_setting_boolean (saved, "ExportOptionalFiles"));
  if (modrinth)
    {
      g_autofree gchar *summary = mesh_instance_setting_string (saved, "ExportSummary", NULL);
      g_assert_cmpstr (summary, ==, "An export summary");
    }
  else
    {
      g_autofree gchar *author = mesh_instance_setting_string (saved, "ExportAuthor", NULL);
      g_assert_cmpstr (author, ==, "Pack team");
      g_assert_cmpint (mesh_instance_setting_integer (saved, "ExportRecommendedRAM"), ==, 4096);
    }
  g_autofree gchar *ignore_path = g_build_filename (mesh_instance_root (saved), ".packignore", NULL);
  g_autofree gchar *ignored = NULL;
  g_assert_true (g_file_get_contents (ignore_path, &ignored, NULL, &error));
  g_assert_no_error (error);
  g_assert_nonnull (strstr (ignored, "options.txt"));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
assert_buffer_text (GtkTextBuffer *buffer, const gchar *expected)
{
  GtkTextIter start, end;
  gtk_text_buffer_get_bounds (buffer, &start, &end);
  g_autofree gchar *text = gtk_text_buffer_get_text (buffer, &start, &end, FALSE);
  g_assert_cmpstr (text, ==, expected);
}

static void
export_mod_list_preview (void)
{
  if (!requires_display (TRUE))
    return;
  const MeshContentListItem first = { .name = "Alpha & Beta", .version = "2.0", .mod_id = "alpha", .filename = "alpha.jar" };
  const MeshContentListItem second = { .name = "Gamma", .mod_id = "gamma" };
  g_autoptr (GPtrArray) items = g_ptr_array_new ();
  g_ptr_array_add (items, (gpointer) &first);
  g_ptr_array_add (items, (gpointer) &second);
  GtkWindow *window = mesh_export_list_dialog_new (NULL, "Fixture pack", items);
  g_clear_pointer (&items, g_ptr_array_unref);
  gtk_window_present (window);
  settle_window_layout ();
  GtkWidget *root = GTK_WIDGET (window);
  GtkDropDown *format = GTK_DROP_DOWN (find_widget (root, GTK_TYPE_DROP_DOWN, NULL));
  GtkWidget *template = find_widget (root, GTK_TYPE_TEXT_VIEW, NULL);
  GtkWidget *panes = find_widget (root, GTK_TYPE_PANED, NULL);
  g_assert_nonnull (format);
  g_assert_nonnull (template);
  g_assert_nonnull (panes);
  GtkWidget *raw = find_widget (gtk_paned_get_start_child (GTK_PANED (panes)), GTK_TYPE_TEXT_VIEW, NULL);
  g_assert_nonnull (raw);
  GtkTextBuffer *pattern = gtk_text_view_get_buffer (GTK_TEXT_VIEW (template));
  GtkTextBuffer *preview = gtk_text_view_get_buffer (GTK_TEXT_VIEW (raw));
  gtk_drop_down_set_selected (format, MESH_LIST_CSV);
  GtkCheckButton *version = find_check (root, "Version");
  g_assert_nonnull (version);
  gtk_check_button_set_active (version, TRUE);
  assert_buffer_text (preview, "Alpha & Beta,2.0\nGamma,");
  gtk_drop_down_set_selected (format, MESH_LIST_TEXT);
  assert_buffer_text (preview, "Alpha & Beta [2.0]\nGamma");
  gtk_text_buffer_set_text (pattern, "{mod_id}:{filename}", -1);
  g_assert_cmpuint (gtk_drop_down_get_selected (format), ==, MESH_LIST_CUSTOM);
  g_assert_false (gtk_widget_get_visible (GTK_WIDGET (version)));
  assert_buffer_text (preview, "alpha:alpha.jar\ngamma:");
  gtk_drop_down_set_selected (format, MESH_LIST_MARKDOWN);
  assert_buffer_text (preview, "- Alpha & Beta [2\\.0]\n- Gamma");
  gtk_drop_down_set_selected (format, MESH_LIST_CUSTOM);
  assert_buffer_text (pattern, "{mod_id}:{filename}");
  g_assert_true (click_label (root, "Cancel"));
}

typedef struct
{
  GStrv mods;
  gboolean done;
} OptionalModResult;

static void
optional_mods_selected (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  OptionalModResult *selection = data;
  g_autoptr (GError) error = NULL;
  selection->mods = mesh_atl_optional_mod_dialog_finish (result, &error);
  g_assert_no_error (error);
  selection->done = TRUE;
}

static void
optional_mod_selection (void)
{
  if (!requires_display (TRUE))
    return;
  const gchar json[] =
      "{\"warnings\":{\"beta\":\"Beta changes the renderer.\"},\"mods\":["
      "{\"name\":\"Alpha\",\"client\":true,\"optional\":true,\"selected\":true,\"recommended\":true,\"group\":\"render\",\"depends\":[\"Shared\"]},"
      "{\"name\":\"Beta\",\"client\":true,\"optional\":true,\"group\":\"render\",\"warning\":\"beta\",\"depends\":[\"Beta Library\"]},"
      "{\"name\":\"Shared\",\"client\":true,\"optional\":true,\"hidden\":true},"
      "{\"name\":\"Beta Library\",\"client\":true,\"optional\":true,\"library\":true},"
      "{\"name\":\"Server only\",\"optional\":true}]}";
  g_autoptr (GBytes) bytes = g_bytes_new_static (json, sizeof json - 1);
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonNode) node = mesh_json_parse (bytes, TRUE, &error);
  g_assert_no_error (error);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 700, 490);
  adw_window_set_content (ADW_WINDOW (window), gtk_box_new (GTK_ORIENTATION_VERTICAL, 0));
  gtk_window_present (window);
  OptionalModResult result = { 0 };
  mesh_atl_optional_mod_dialog_choose (GTK_WIDGET (window), json_node_get_object (node), NULL, optional_mods_selected, &result);
  AdwAlertDialog *dialog = wait_for_alert (window, "Optional Mods");
  GtkListBox *rows = GTK_LIST_BOX (find_widget (GTK_WIDGET (dialog), GTK_TYPE_LIST_BOX, NULL));
  g_assert_nonnull (rows);
  GtkListBoxRow *first = gtk_list_box_get_row_at_index (rows, 0);
  GtkListBoxRow *second = gtk_list_box_get_row_at_index (rows, 1);
  g_assert_cmpstr (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (first)), ==, "Alpha");
  g_assert_cmpstr (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (second)), ==, "Beta");
  g_assert_null (gtk_list_box_get_row_at_index (rows, 2));
  GtkCheckButton *alpha = GTK_CHECK_BUTTON (find_widget (GTK_WIDGET (first), GTK_TYPE_CHECK_BUTTON, NULL));
  GtkCheckButton *beta = GTK_CHECK_BUTTON (find_widget (GTK_WIDGET (second), GTK_TYPE_CHECK_BUTTON, NULL));
  g_assert_true (gtk_check_button_get_active (alpha));
  g_assert_false (gtk_check_button_get_active (beta));
  g_assert_true (click_label (GTK_WIDGET (dialog), "Clear All"));
  g_assert_false (gtk_check_button_get_active (alpha));
  g_assert_true (click_label (GTK_WIDGET (dialog), "Select Recommended"));
  g_assert_true (gtk_check_button_get_active (alpha));

  gtk_check_button_set_active (beta, TRUE);
  AdwAlertDialog *warning = wait_for_alert (window, "Warning");
  g_assert_true (click_label (GTK_WIDGET (warning), "No"));
  settle_window_layout ();
  g_assert_true (gtk_check_button_get_active (alpha));
  g_assert_false (gtk_check_button_get_active (beta));
  gtk_check_button_set_active (beta, TRUE);
  warning = wait_for_alert (window, "Warning");
  g_assert_true (click_label (GTK_WIDGET (warning), "Yes"));
  settle_window_layout ();
  g_assert_false (gtk_check_button_get_active (alpha));
  g_assert_true (gtk_check_button_get_active (beta));
  g_assert_true (click_label (GTK_WIDGET (dialog), "Install"));
  settle_window_layout ();
  g_assert_true (result.done);
  g_auto (GStrv) mods = result.mods;
  g_assert_nonnull (mods);
  g_assert_cmpuint (g_strv_length (mods), ==, 2);
  g_assert_cmpstr (mods[0], ==, "Beta");
  g_assert_cmpstr (mods[1], ==, "Beta Library");
  gtk_window_destroy (window);
}

static void
component_identity_selected (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GError) error = NULL;
  *(MeshComponentIdentity **) data = mesh_new_component_dialog_finish (result, &error);
  g_assert_no_error (error);
}

static void
new_component_validation (void)
{
  if (!requires_display (TRUE))
    return;
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  adw_window_set_content (ADW_WINDOW (window), gtk_box_new (GTK_ORIENTATION_VERTICAL, 0));
  gtk_window_present (window);
  const gchar *const blacklist[] = { "org.gnome.gitlab.msduman.meshmc.custom.alpha", "net.minecraft", NULL };
  g_autoptr (MeshComponentIdentity) result = NULL;
  mesh_new_component_dialog_choose (GTK_WIDGET (window), "Alpha", NULL, blacklist, NULL, component_identity_selected, &result);
  AdwAlertDialog *dialog = wait_for_alert (window, "Add Empty Component");
  GtkWidget *name = gtk_widget_get_first_child (adw_alert_dialog_get_extra_child (dialog));
  GtkWidget *uid = gtk_widget_get_next_sibling (name);
  g_assert_false (adw_alert_dialog_get_response_enabled (dialog, "ok"));
  gtk_editable_set_text (GTK_EDITABLE (name), "  Pack Test 26  ");
  g_assert_cmpstr (gtk_entry_get_placeholder_text (GTK_ENTRY (uid)), ==, "org.gnome.gitlab.msduman.meshmc.custom.packtest");
  g_assert_true (adw_alert_dialog_get_response_enabled (dialog, "ok"));
  gtk_editable_set_text (GTK_EDITABLE (uid), " net.minecraft ");
  g_assert_false (adw_alert_dialog_get_response_enabled (dialog, "ok"));
  gtk_editable_set_text (GTK_EDITABLE (uid), " org.example.fixture ");
  g_assert_true (adw_alert_dialog_get_response_enabled (dialog, "ok"));
  g_assert_true (click_label (GTK_WIDGET (dialog), "OK"));
  settle_window_layout ();
  g_assert_nonnull (result);
  g_assert_cmpstr (result->name, ==, "Pack Test 26");
  g_assert_cmpstr (result->uid, ==, "org.example.fixture");
  gtk_window_destroy (window);
}

static void
shortcut_dialog_writes_script (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-shortcut-dialog-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/demo/instance.cfg", "InstanceType=OneSix\nname=Demo\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  g_autofree gchar *icon_directory = g_build_filename (root, "icons", NULL);
  g_autoptr (MeshIconList) icons = mesh_icon_list_new (NULL, icon_directory, NULL, NULL, NULL, &error);
  g_assert_no_error (error);
  g_autofree gchar *program = g_find_program_in_path ("java");
  g_assert_nonnull (program);
  GtkWindow *window = mesh_create_shortcut_dialog_new (NULL, instance, NULL, icons, NULL, program, root);
  gtk_window_present (window);
  settle_window_layout ();
  GtkWidget *submit = gtk_window_get_default_widget (window);
  g_assert_nonnull (submit);
  g_assert_false (gtk_widget_is_sensitive (submit));
#if defined(__APPLE__)
  const gchar *script_label = "Create a .command script instead of an app";
  const gchar *extension = ".command";
#else
  const gchar *script_label = "Create script instead of shortcut";
  const gchar *extension = ".sh";
#endif
  GtkCheckButton *script = find_check (GTK_WIDGET (window), script_label);
  GtkCheckButton *offline = find_check (GTK_WIDGET (window), "Launch in offline mode");
  GtkCheckButton *custom_name = find_check (GTK_WIDGET (window), "Set offline mode username:");
  g_assert_nonnull (script);
  g_assert_nonnull (offline);
  g_assert_nonnull (custom_name);
  g_assert_false (gtk_widget_is_sensitive (GTK_WIDGET (custom_name)));
  gtk_check_button_set_active (script, TRUE);
  gtk_check_button_set_active (offline, TRUE);
  gtk_check_button_set_active (custom_name, TRUE);
  g_autofree gchar *stem = g_build_filename (root, "Play Demo", NULL);
  GtkWidget *path = find_widget (GTK_WIDGET (window), GTK_TYPE_ENTRY, NULL);
  g_assert_nonnull (path);
  gtk_editable_set_text (GTK_EDITABLE (path), stem);
  g_assert_false (gtk_widget_is_sensitive (submit));
  GtkWidget *username = find_widget (gtk_widget_get_parent (GTK_WIDGET (custom_name)), GTK_TYPE_ENTRY, NULL);
  g_assert_nonnull (username);
  gtk_editable_set_text (GTK_EDITABLE (username), "TestPlayer");
  g_assert_true (gtk_widget_is_sensitive (submit));
  g_autofree gchar *cwd = g_get_current_dir ();
  g_assert_cmpint (g_chdir (root), ==, 0);
  g_signal_emit_by_name (submit, "clicked");
  g_assert_cmpuint (mesh_instance_shortcuts_count (mesh_instance_root (instance)), ==, 1);
  g_assert_cmpint (g_chdir (cwd), ==, 0);

  g_autofree gchar *output = g_strconcat (stem, extension, NULL);
  g_autofree gchar *contents = NULL;
  g_assert_true (g_file_get_contents (output, &contents, NULL, &error));
  g_assert_no_error (error);
  g_assert_nonnull (strstr (contents, "--dir"));
  g_assert_nonnull (strstr (contents, "--launch"));
  g_assert_nonnull (strstr (contents, "--offline"));
  g_assert_nonnull (strstr (contents, "--name"));
  g_assert_nonnull (strstr (contents, "TestPlayer"));
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
export_dialog_saves_exclusions (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-export-dialog-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/demo/instance.cfg", "InstanceType=OneSix\nname=Demo\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  put (root, "instances/demo/notes.txt", "notes");
  put (root, "instances/demo/options.txt", "options");
  put (root, "instances/demo/.packignore", "options.txt");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  GtkWindow *window = mesh_export_instance_dialog_new (NULL, instance, NULL);
  gtk_window_present (window);
  settle_window_layout ();
  GtkCheckButton *notes = find_check (GTK_WIDGET (window), "notes.txt");
  GtkCheckButton *options = find_check (GTK_WIDGET (window), "options.txt");
  g_assert_nonnull (notes);
  g_assert_nonnull (options);
  g_assert_true (gtk_check_button_get_active (notes));
  g_assert_false (gtk_check_button_get_active (options));
  gtk_check_button_set_active (notes, FALSE);
  gtk_check_button_set_active (options, TRUE);
  GtkColumnView *table = GTK_COLUMN_VIEW (find_widget (GTK_WIDGET (window), GTK_TYPE_COLUMN_VIEW, NULL));
  g_assert_nonnull (table);
  g_autoptr (GtkColumnViewColumn) size = g_list_model_get_item (gtk_column_view_get_columns (table), 1);
  gtk_column_view_sort_by_column (table, size, GTK_SORT_DESCENDING);
  settle_window_layout ();
  notes = find_check (GTK_WIDGET (window), "notes.txt");
  g_assert_nonnull (notes);
  g_assert_false (gtk_check_button_get_active (notes));
  gtk_window_close (window);
  g_autofree gchar *filter = g_build_filename (mesh_instance_root (instance), ".packignore", NULL);
  g_autofree gchar *contents = NULL;
  g_assert_true (g_file_get_contents (filter, &contents, NULL, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (contents, ==, "notes.txt");
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
mods_filter_and_toggle (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-page-actions-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/demo/instance.cfg", "InstanceType=OneSix\nname=Demo\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  const gchar *game = mesh_instance_path (instance, MESH_INSTANCE_GAME_ROOT);
  g_assert_nonnull (game);
  g_autofree gchar *directory = g_build_filename (game, "mods", NULL);
  g_assert_true (mesh_fs_ensure_directory (directory, &error));
  g_assert_no_error (error);
  g_autofree gchar *alpha = g_build_filename (directory, "alpha.jar", NULL);
  g_autofree gchar *disabled = g_strconcat (alpha, ".disabled", NULL);
  g_autofree gchar *beta = g_build_filename (directory, "beta.jar", NULL);
  const gchar *const files[] = { alpha, beta };
  const gchar *const mod_names[] = { "Alpha", "Beta" };
  for (guint i = 0; i < G_N_ELEMENTS (files); ++i)
    {
      g_autofree gchar *json = g_strdup_printf (
          "{\"schemaVersion\":1,\"id\":\"fixture\",\"name\":\"%s\",\"version\":\"1.2\",\"authors\":[{\"name\":\"%s Team\"}]}",
          mod_names[i], mod_names[i]);
      g_autoptr (GBytes) bytes = g_bytes_new_static (json, strlen (json));
      const MeshZipEntry entry = { .name = "fabric.mod.json", .contents = bytes };
      g_assert_true (mesh_zip_write (files[i], &entry, 1, NULL, NULL, NULL, &error));
      g_assert_no_error (error);
    }
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  g_autoptr (MeshModFolder) folder = mesh_mod_folder_new (directory, MESH_MOD_FOLDER_MODS);
  g_assert_true (mesh_mod_folder_reload (folder, &error));
  g_assert_no_error (error);
  MeshPageSpec spec = mesh_mod_folder_page_new (instance, folder, settings, "mods", "Mods", "Loader-mods", MESH_CONTENT_MOD, NULL, NULL, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  adw_window_set_content (ADW_WINDOW (window), spec.content);
  gtk_window_set_default_size (window, 600, 500);
  gtk_window_present (window);
  settle_window_layout ();
  GtkWidget *table = find_widget (spec.content, GTK_TYPE_COLUMN_VIEW, NULL);
  GtkWidget *search = find_widget (spec.content, GTK_TYPE_SEARCH_ENTRY, NULL);
  g_assert_nonnull (table);
  g_assert_nonnull (search);
  GtkSelectionModel *selection = gtk_column_view_get_model (GTK_COLUMN_VIEW (table));
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (selection)), ==, 2);
  gtk_editable_set_text (GTK_EDITABLE (search), "ALPHA TEAM");
  g_signal_emit_by_name (search, "search-changed");
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (selection)), ==, 1);
  g_assert_true (gtk_selection_model_select_item (selection, 0, TRUE));
  g_assert_true (gtk_widget_activate_action (spec.content, "mod-folder.disable", NULL));
  g_assert_false (g_file_test (alpha, G_FILE_TEST_EXISTS));
  g_assert_true (g_file_test (disabled, G_FILE_TEST_IS_REGULAR));
  g_signal_emit_by_name (table, "activate", 0u);
  g_assert_true (g_file_test (alpha, G_FILE_TEST_IS_REGULAR));
  g_assert_false (g_file_test (disabled, G_FILE_TEST_EXISTS));
  g_assert_true (gtk_selection_model_select_item (selection, 0, TRUE));
  mesh_instance_set_running (instance, TRUE);
  g_assert_true (gtk_widget_activate_action (spec.content, "mod-folder.remove", NULL));
  g_assert_true (g_file_test (alpha, G_FILE_TEST_IS_REGULAR));
  mesh_instance_set_running (instance, FALSE);
  g_assert_true (gtk_widget_activate_action (spec.content, "mod-folder.remove", NULL));
  g_assert_false (g_file_test (alpha, G_FILE_TEST_EXISTS));
  g_assert_true (g_file_test (beta, G_FILE_TEST_IS_REGULAR));
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (selection)), ==, 0);
  gtk_window_destroy (window);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
mods_page_loads_off_thread (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-mod-page-async-XXXXXX", &error);
  g_assert_no_error (error);
  put (root, "instances/demo/instance.cfg", "InstanceType=OneSix\nname=Demo\n");
  put (root, "instances/demo/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "demo");
  const gchar *game = mesh_instance_path (instance, MESH_INSTANCE_GAME_ROOT);
  g_autofree gchar *directory = g_build_filename (game, "mods", NULL);
  g_assert_true (mesh_fs_ensure_directory (directory, &error));
  g_assert_no_error (error);
  enum
  {
    MODS = 120
  };
  for (guint i = 0; i < MODS; ++i)
    {
      g_autofree gchar *id = g_strdup_printf ("fixture-%03u", i);
      g_autofree gchar *json = g_strdup_printf (
          "{\"schemaVersion\":1,\"id\":\"%s\",\"name\":\"%s\",\"version\":\"1\"}", id, id);
      g_autoptr (GBytes) bytes = g_bytes_new_static (json, strlen (json));
      const MeshZipEntry entry = { .name = "fabric.mod.json", .contents = bytes };
      g_autofree gchar *file = g_strconcat (directory, G_DIR_SEPARATOR_S, id, ".jar", NULL);
      g_assert_true (mesh_zip_write (file, &entry, 1, NULL, NULL, NULL, &error));
      g_assert_no_error (error);
    }
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  g_autoptr (MeshModFolder) folder = mesh_mod_folder_new (directory, MESH_MOD_FOLDER_MODS);
  MeshPageSpec spec = mesh_mod_folder_page_new (instance, folder, settings, "mods", "Mods", "Loader-mods", MESH_CONTENT_MOD, NULL, NULL, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  adw_window_set_content (ADW_WINDOW (window), spec.content);
  gtk_window_set_default_size (window, 600, 500);
  gtk_window_present (window);
  settle_window_layout ();
  spec.opened (spec.content);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_mod_folder_model (folder)), ==, 0);
  gint64 deadline = g_get_monotonic_time () + 30 * G_USEC_PER_SEC;
  while (g_list_model_get_n_items (mesh_mod_folder_model (folder)) < MODS && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_cmpuint (g_list_model_get_n_items (mesh_mod_folder_model (folder)), ==, MODS);
  spec.closed (spec.content);
  gtk_window_destroy (window);
  settle_window_layout ();
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
screenshot_file_actions (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-screenshot-actions-XXXXXX", &error);
  g_assert_no_error (error);
  const guint8 pixel[] = { 90, 160, 230 };
  g_autoptr (GBytes) bytes = g_bytes_new_static (pixel, sizeof pixel);
  g_autoptr (GdkTexture) texture = gdk_memory_texture_new (1, 1, GDK_MEMORY_R8G8B8, bytes, sizeof pixel);
  g_autoptr (GBytes) png = gdk_texture_save_to_png_bytes (texture);
  g_autofree gchar *first = g_build_filename (root, "first.png", NULL);
  g_autofree gchar *second = g_build_filename (root, "second.png", NULL);
  g_autofree gchar *renamed = g_build_filename (root, "renamed.png", NULL);
  g_assert_true (mesh_fs_write (first, png, &error));
  g_assert_no_error (error);
  put (root, "notes.txt", "not a screenshot");
  MeshPageSpec spec = mesh_screenshots_page_new (root, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  adw_window_set_content (ADW_WINDOW (window), spec.content);
  gtk_window_set_default_size (window, 560, 420);
  gtk_window_present (window);
  spec.opened (spec.content);
  settle_window_layout ();
  GtkWidget *grid = find_widget (spec.content, GTK_TYPE_GRID_VIEW, NULL);
  g_assert_nonnull (grid);
  GtkSelectionModel *model = gtk_grid_view_get_model (GTK_GRID_VIEW (grid));
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 1);
  GtkWidget *popover = GTK_WIDGET (assert_action_bar (spec.content, "screenshotsToolBar"));
  GtkWidget *rename = find_button (popover, "Rename");
  GtkWidget *remove = find_button (popover, "Delete");
  GtkWidget *copy_image = find_button (popover, "Copy Image");
  g_assert_nonnull (rename);
  g_assert_nonnull (remove);
  g_assert_nonnull (copy_image);
  g_assert_false (gtk_widget_get_sensitive (rename));
  g_assert_true (gtk_selection_model_select_item (model, 0, TRUE));
  g_assert_true (gtk_widget_get_sensitive (copy_image));
  g_signal_emit_by_name (rename, "clicked");
  settle_window_layout ();
  AdwDialog *dialog = adw_window_get_visible_dialog (ADW_WINDOW (window));
  g_assert_true (ADW_IS_ALERT_DIALOG (dialog));
  GtkEditable *entry = GTK_EDITABLE (adw_alert_dialog_get_extra_child (ADW_ALERT_DIALOG (dialog)));
  g_assert_cmpstr (gtk_editable_get_text (entry), ==, "first.png");
  gtk_editable_set_text (entry, "renamed.png");
  g_assert_true (click_label (GTK_WIDGET (dialog), "Rename"));
  settle_window_layout ();
  g_assert_true (g_file_test (renamed, G_FILE_TEST_IS_REGULAR));
  g_assert_false (g_file_test (first, G_FILE_TEST_EXISTS));

  g_assert_true (mesh_fs_write (second, png, &error));
  g_assert_no_error (error);
  gint64 deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;
  while (g_list_model_get_n_items (G_LIST_MODEL (model)) != 2 && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 2);
  g_assert_true (gtk_selection_model_select_all (model));
  g_assert_false (gtk_widget_get_sensitive (copy_image));
  g_signal_emit_by_name (remove, "clicked");
  settle_window_layout ();
  dialog = adw_window_get_visible_dialog (ADW_WINDOW (window));
  g_assert_true (ADW_IS_ALERT_DIALOG (dialog));
  g_assert_true (click_label (GTK_WIDGET (dialog), "Yes"));
  settle_window_layout ();
  g_assert_false (g_file_test (renamed, G_FILE_TEST_EXISTS));
  g_assert_false (g_file_test (second, G_FILE_TEST_EXISTS));
  spec.closed (spec.content);
  gtk_window_destroy (window);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
world_action_dialogs (void)
{
  if (!requires_display (TRUE))
    return;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-world-dialogs-XXXXXX", NULL);
  g_assert_nonnull (root);
  put (root, "instances/test/instance.cfg", "InstanceType=OneSix\nname=Fixture\n");
  put (root, "instances/test/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  const guint8 nbt[] = { 10, 0, 0, 10, 0, 4, 'D', 'a', 't', 'a', 0, 0 };
  g_autoptr (GBytes) raw = g_bytes_new_static (nbt, sizeof nbt);
  g_autoptr (GBytes) level = mesh_gzip_compress (raw, NULL);
  g_assert_nonnull (level);
  g_autofree gchar *level_path = g_build_filename (root, "instances", "test", ".minecraft", "saves", "Survival", "level.dat", NULL);
  g_assert_true (mesh_fs_write (level_path, level, NULL));
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "test");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));
  MeshWorldList *worlds = mesh_minecraft_instance_worlds (MESH_MINECRAFT_INSTANCE (instance), NULL);
  g_autoptr (MeshSettings) settings = mesh_settings_new ();
  MeshPageSpec page = mesh_world_list_page_new (instance, worlds, settings, NULL, NULL, NULL, NULL, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  adw_window_set_content (ADW_WINDOW (window), page.content);
  gtk_window_present (window);
  GtkColumnView *table = GTK_COLUMN_VIEW (find_widget (page.content, GTK_TYPE_COLUMN_VIEW, NULL));
  g_assert_nonnull (table);
  gtk_single_selection_set_selected (GTK_SINGLE_SELECTION (gtk_column_view_get_model (table)), 0);

  g_assert_true (gtk_widget_activate_action (page.content, "worlds.rename", NULL));
  AdwAlertDialog *rename = wait_for_alert (window, "Rename World");
  g_assert_cmpstr (adw_alert_dialog_get_response_label (rename, "ok"), ==, "Rename");
  GtkEditable *entry = GTK_EDITABLE (adw_alert_dialog_get_extra_child (rename));
  g_assert_cmpstr (gtk_editable_get_text (entry), ==, "Survival");
  g_assert_false (gtk_editable_get_selection_bounds (entry, NULL, NULL));
  g_assert_true (adw_dialog_close (ADW_DIALOG (rename)));
  settle_window_layout ();

  for (guint attempt = 0; attempt < 2; ++attempt)
    {
      g_assert_true (gtk_widget_activate_action (page.content, "worlds.remove", NULL));
      AdwAlertDialog *remove = wait_for_alert (window, "Delete World?");
      g_assert_nonnull (strstr (adw_alert_dialog_get_body (remove), "Survival"));
      g_assert_cmpstr (adw_alert_dialog_get_default_response (remove), ==, "cancel");
      g_assert_cmpint (adw_alert_dialog_get_response_appearance (remove, "delete"), ==, ADW_RESPONSE_DESTRUCTIVE);
      g_assert_true (click_label (GTK_WIDGET (remove), attempt == 0 ? "Cancel" : "Delete"));
      settle_window_layout ();
      g_assert_cmpint (g_file_test (level_path, G_FILE_TEST_EXISTS), ==, attempt == 0);
    }
  gtk_window_destroy (window);
  g_assert_true (mesh_fs_remove (root, NULL));
}

static void
content_download_discard (void)
{
  if (!requires_display (TRUE))
    return;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-download-dialog-XXXXXX", NULL);
  g_assert_nonnull (root);
  put (root, "instances/test/instance.cfg", "InstanceType=OneSix\nname=Fixture\n");
  put (root, "instances/test/mmc-pack.json", "{\"formatVersion\":1,\"components\":[]}");
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstance) instance = mesh_instance_list_find (instances, "test");
  g_assert_true (MESH_IS_MINECRAFT_INSTANCE (instance));
  GtkWindow *parent = GTK_WINDOW (adw_window_new ());
  gtk_window_present (parent);
  GtkWindow *window = mesh_download_content_dialog_new (parent, MESH_MINECRAFT_INSTANCE (instance), NULL, MESH_CONTENT_MOD);
  g_autoptr (GtkWindow) hold = g_object_ref (window);
  gtk_window_present (window);
  GtkWidget *review = find_button (GTK_WIDGET (window), "Review Downloads");
  g_assert_nonnull (review);
  g_assert_nonnull (gtk_widget_get_ancestor (review, ADW_TYPE_HEADER_BAR));
  g_assert_false (gtk_widget_is_sensitive (review));

  MeshModOrigin first = { .name = "First", .filename = "first.jar" };
  MeshModOrigin second = { .name = "Second", .filename = "second.jar" };
  mesh_download_content_dialog_queue (window, &(MeshDownloadItem){ .origin = &first });
  g_assert_true (gtk_widget_is_sensitive (review));
  g_assert_true (click_label (GTK_WIDGET (window), "Cancel"));
  AdwAlertDialog *dialog = wait_for_alert (window, "Discard Download Selection?");
  g_assert_cmpstr (adw_alert_dialog_get_body (dialog), ==, "1 selected item will be removed from the download queue.");
  g_assert_cmpstr (adw_alert_dialog_get_default_response (dialog), ==, "cancel");
  g_assert_true (adw_dialog_close (ADW_DIALOG (dialog)));
  settle_window_layout ();
  g_assert_true (mesh_download_content_dialog_queued (window, first.name));

  mesh_download_content_dialog_queue (window, &(MeshDownloadItem){ .origin = &second });
  gtk_window_close (window);
  dialog = wait_for_alert (window, "Discard Download Selection?");
  g_assert_cmpstr (adw_alert_dialog_get_body (dialog), ==, "2 selected items will be removed from the download queue.");
  g_assert_true (click_label (GTK_WIDGET (dialog), "Discard"));
  settle_window_layout ();
  g_assert_false (gtk_widget_get_visible (GTK_WIDGET (window)));
  gtk_window_destroy (parent);
  g_assert_true (mesh_fs_remove (root, NULL));
}

static guint summary_items_freed;

static void
free_summary_item (gpointer data)
{
  ++summary_items_freed;
  mesh_download_item_free (data);
}

static void
free_summary_dependency (gpointer data)
{
  MeshResolvedDependency *dependency = data;
  free_summary_item (dependency->download);
  g_free (dependency);
}

static void
summary_confirmed (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GError) error = NULL;
  *(GPtrArray **) data = mesh_download_summary_dialog_finish (result, &error);
  g_assert_no_error (error);
}

static void
download_summary_ownership (void)
{
  if (!requires_display (TRUE))
    return;
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 800, 650);
  gtk_window_present (window);
  MeshModOrigin mod = { .name = "Example Mod", .filename = "example.jar" };
  MeshModOrigin library = { .name = "Example Library", .filename = "library.jar", .dependency = TRUE };
  g_autoptr (GPtrArray) selected = g_ptr_array_new_with_free_func (free_summary_item);
  g_ptr_array_add (selected, mesh_download_item_copy (&(MeshDownloadItem){ .origin = &mod }));
  g_autoptr (GPtrArray) dependencies = g_ptr_array_new_with_free_func (free_summary_dependency);
  MeshResolvedDependency *dependency = g_new0 (MeshResolvedDependency, 1);
  dependency->required = TRUE; /* required dependencies are preselected for download */
  dependency->download = mesh_download_item_copy (&(MeshDownloadItem){ .origin = &library });
  g_ptr_array_add (dependencies, dependency);
  g_autoptr (GPtrArray) plan = NULL;
  summary_items_freed = 0;
  mesh_download_summary_dialog_choose (GTK_WIDGET (window), selected, dependencies, MESH_CONTENT_MOD, NULL, summary_confirmed, &plan);
  AdwAlertDialog *dialog = wait_for_alert (window, "Confirm mods selection");
  g_assert_cmpuint (summary_items_freed, ==, 0);
  g_assert_true (click_label (GTK_WIDGET (dialog), "Download"));
  iterate ();
  g_assert_nonnull (plan);
  g_assert_cmpuint (plan->len, ==, 2);
  g_assert_cmpuint (summary_items_freed, ==, 0);
  g_clear_pointer (&selected, g_ptr_array_unref);
  g_clear_pointer (&dependencies, g_ptr_array_unref);
  g_assert_cmpuint (summary_items_freed, ==, 2);
  g_assert_cmpstr (((MeshDownloadItem *) plan->pdata[0])->origin->filename, ==, "example.jar");
  g_assert_cmpstr (((MeshDownloadItem *) plan->pdata[1])->origin->filename, ==, "library.jar");
  gtk_window_destroy (window);
  iterate ();
}

static void
pack_prompts (void)
{
  if (!requires_display (TRUE))
    return;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-pack-dialog-ui-XXXXXX", NULL);
  g_assert_nonnull (root);
  g_autofree gchar *downloads = g_build_filename (root, "Downloads", NULL);
  g_assert_true (mesh_fs_ensure_directory (downloads, NULL));
  g_autoptr (MeshInstanceList) instances = instances_new (root);
  g_autoptr (MeshInstanceTask) task = mesh_pack_install_task_new (install_prompt_fixture, downloads, NULL);
  const MeshInstanceTaskOptions options = { .name = "Dialog Fixture" };
  mesh_instance_task_configure (task, &options);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 800, 650);
  gtk_window_present (window);
  g_autofree gchar *id = NULL;
  mesh_gui_run_instance_task_async (GTK_WIDGET (window), instances, task, "Importing...", "Stop", installed_fixture, &id);

  AdwAlertDialog *trust = wait_for_alert (window, "Install Unverified Files?");
  GListModel *dialogs = adw_window_get_dialogs (ADW_WINDOW (window));
  g_assert_cmpuint (g_list_model_get_n_items (dialogs), ==, 2);
  g_autoptr (AdwDialog) progress = g_list_model_get_item (dialogs, 0);
  g_assert_cmpstr (adw_dialog_get_title (progress), ==, "Please wait...");
  GtkProgressBar *overall = GTK_PROGRESS_BAR (find_widget (GTK_WIDGET (progress), GTK_TYPE_PROGRESS_BAR, NULL));
  g_assert_cmpfloat (gtk_progress_bar_get_fraction (overall), ==, 2.0 / 3.0);
  GtkWidget *steps = find_widget (GTK_WIDGET (progress), GTK_TYPE_SCROLLED_WINDOW, NULL);
  g_assert_false (gtk_widget_get_visible (steps));
  g_assert_false (adw_alert_dialog_get_response_enabled (trust, "install"));
  GtkWidget *confirm = find_widget (GTK_WIDGET (trust), GTK_TYPE_CHECK_BUTTON, NULL);
  g_assert_nonnull (confirm);
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while (!gtk_widget_is_sensitive (confirm) && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_true (gtk_widget_is_sensitive (confirm));
  gtk_check_button_set_active (GTK_CHECK_BUTTON (confirm), TRUE);
  wait_for_response (trust, "install");
  g_assert_true (click_label (GTK_WIDGET (trust), "Install Anyway"));

  AdwAlertDialog *manual = wait_for_alert (window, "Restricted Mods");
  g_assert_false (adw_alert_dialog_get_response_enabled (manual, "continue"));
  put (downloads, "diagonalwallfix-1.0.0-forge-1.20.1.jar", "fixture");
  wait_for_response (manual, "continue");
  g_assert_true (click_label (GTK_WIDGET (manual), "Continue"));
  deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while (!id && g_get_monotonic_time () < deadline)
    {
      iterate ();
      g_usleep (10000);
    }
  g_assert_nonnull (id);
  gtk_window_destroy (window);
  iterate ();
  g_assert_true (mesh_fs_remove (root, NULL));
}

static void
skin_render (void)
{
  if (!requires_display (TRUE))
    return;
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 350, 350);
  GtkWidget *widget = mesh_skin_widget_new ();
  adw_window_set_content (ADW_WINDOW (window), widget);
  g_autoptr (GdkPixbuf) skin = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 64, 64);
  g_autoptr (GdkPixbuf) face = gdk_pixbuf_new_subpixbuf (skin, 8, 8, 8, 8);
  g_autoptr (GdkPixbuf) cover = gdk_pixbuf_new_subpixbuf (skin, 40, 8, 8, 8);
  gdk_pixbuf_fill (skin, 0);
  gdk_pixbuf_fill (face, 0x0000ffff);
  gdk_pixbuf_fill (cover, 0xff000080);
  mesh_skin_widget_set_all (MESH_SKIN_WIDGET (widget), MESH_SKIN_CLASSIC, skin, NULL);
  gtk_window_present (window);
  iterate ();
  GtkGLArea *area = GTK_GL_AREA (widget);
  gtk_gl_area_make_current (area);
  g_assert_no_error (gtk_gl_area_get_error (area));
  gtk_gl_area_attach_buffers (area);
  gboolean drawn = FALSE;
  g_signal_emit_by_name (area, "render", gtk_gl_area_get_context (area), &drawn);
  g_assert_true (drawn);
  GLint viewport[4];
  glGetIntegerv (GL_VIEWPORT, viewport);
  guint8 pixel[4];
  glReadPixels (viewport[2] / 2, viewport[3] * 5 / 6, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_cmpuint (pixel[0], >=, 127);
  g_assert_cmpuint (pixel[0], <=, 129);
  g_assert_cmpuint (pixel[2], >=, 126);
  g_assert_cmpuint (pixel[2], <=, 128);
  g_assert_cmpuint (pixel[3], ==, 255);
  gtk_window_destroy (window);
}

static void
description_image_response (SoupServer *server, SoupServerMessage *message, const gchar *path, GHashTable *query, gpointer data)
{
  (void) server;
  (void) path;
  (void) query;
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
  soup_server_message_set_response (message, "image/png", SOUP_MEMORY_COPY, g_bytes_get_data (data, NULL),
                                    g_bytes_get_size (data));
}

static void
project_description_markdown (void)
{
  if (!requires_display (TRUE))
    return;
  g_autoptr (GdkPixbuf) banner = gdk_pixbuf_new (GDK_COLORSPACE_RGB, FALSE, 8, 120, 40);
  gdk_pixbuf_fill (banner, 0x3465a4ff);
  g_autoptr (GError) error = NULL;
  gchar *png_data = NULL;
  gsize png_size = 0;
  g_assert_true (gdk_pixbuf_save_to_buffer (banner, &png_data, &png_size, "png", &error, NULL));
  g_assert_no_error (error);
  g_autoptr (GBytes) png = g_bytes_new_take (png_data, png_size);
  g_autoptr (SoupServer) server = soup_server_new (NULL, &error);
  g_assert_no_error (error);
  soup_server_add_handler (server, NULL, description_image_response, png, NULL);
  if (!soup_server_listen_local (server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error))
    {
      g_test_skip (error->message);
      return;
    }
  GSList *uris = soup_server_get_uris (server);
  g_autoptr (GUri) base = g_uri_ref (uris->data);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);
  g_autofree gchar *image_uri = g_uri_to_string (base);
  g_autofree gchar *markdown = g_strconcat (
      "Sodium is a powerful optimization mod for the Minecraft client, which greatly improves frame rates.\n"
      "\n"
      "<center> <img src=\"",
      image_uri, "\" alt=\"Sodium 0.4 Comparison\"></img> <p> spacing </p> </center>\n"
                 "\n"
                 "<h1 id=\"installation\">📥 Installation Guide</h1>\n"
                 "Sodium is available for **multiple mod loaders**, and you should generally not need to `configure` anything.\n",
      NULL);
  g_autofree gchar *html = mesh_modrinth_render_description (markdown);
  g_assert_nonnull (html);
  g_autofree gchar *expected_img = g_strconcat ("<img src=\"", image_uri, NULL);
  g_assert_nonnull (strstr (html, expected_img));
  g_assert_null (strstr (html, "&lt;img"));
  g_assert_null (strstr (html, "&lt;center&gt;"));

  g_autoptr (SoupSession) session = soup_session_new ();
  GtkWidget *page = mesh_project_description_page_new (session, NULL);
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_default_size (window, 400, 350);
  adw_window_set_content (ADW_WINDOW (window), page);
  gtk_window_present (window);
  iterate ();
  mesh_project_description_page_set_html (page, html, NULL);
  settle_window_layout ();

  GtkTextView *text = GTK_TEXT_VIEW (find_widget (page, GTK_TYPE_TEXT_VIEW, NULL));
  g_assert_nonnull (text);
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (text);
  GtkTextIter start, end;
  gtk_text_buffer_get_bounds (buffer, &start, &end);
  g_autofree gchar *rendered = gtk_text_buffer_get_text (buffer, &start, &end, FALSE);
  /* The embedded markup is rendered, not displayed as literal text. */
  g_assert_null (strstr (rendered, "<img"));
  g_assert_null (strstr (rendered, "<center>"));
  g_assert_null (strstr (rendered, "<h1"));
  g_assert_null (strstr (rendered, "&lt;"));
  g_assert_nonnull (strstr (rendered, "Sodium is a powerful optimization mod"));
  g_assert_nonnull (strstr (rendered, "Installation Guide"));
  g_assert_nonnull (strstr (rendered, "multiple mod loaders"));
  g_assert_nonnull (strstr (rendered, "configure"));

  /* Headings from the markup keep the heading style, markdown emphasis is styled. */
  static const struct
  {
    const gchar *text;
    const gchar *tag;
  } styled_words[] = {
    { "Installation Guide", "heading" },
    { "multiple mod loaders", "bold" },
    { "configure", "code" },
  };
  GtkTextTagTable *tag_table = gtk_text_buffer_get_tag_table (buffer);
  for (gsize i = 0; i < G_N_ELEMENTS (styled_words); ++i)
    {
      const gchar *found = strstr (rendered, styled_words[i].text);
      g_assert_nonnull (found);
      GtkTextIter at;
      gtk_text_buffer_get_iter_at_offset (buffer, &at, (gint) (found - rendered));
      GSList *tags = gtk_text_iter_get_tags (&at);
      g_assert_nonnull (g_slist_find (tags, gtk_text_tag_table_lookup (tag_table, styled_words[i].tag)));
      g_slist_free (tags);
    }

  /* The downloaded image becomes a visible, sized inline picture: the text
   * view must reserve real space for it (a bare GtkPicture measures 0x0). */
  GtkWidget *picture = NULL;
  gint64 deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  while (g_get_monotonic_time () < deadline)
    {
      for (GtkWidget *child = gtk_widget_get_first_child (GTK_WIDGET (text)); child; child = gtk_widget_get_next_sibling (child))
        if (GTK_IS_PICTURE (child))
          picture = child;
      if (picture && gtk_widget_get_visible (picture) && gtk_widget_get_width (picture) > 2 && gtk_widget_get_height (picture) > 2)
        break;
      iterate ();
      g_usleep (50000);
    }
  g_assert_nonnull (picture);
  g_assert_true (gtk_widget_get_visible (picture));
  g_assert_cmpint (gtk_widget_get_width (picture), >, 2);
  g_assert_cmpint (gtk_widget_get_height (picture), >, 2);
  g_test_message ("picture allocated %dx%d", gtk_widget_get_width (picture), gtk_widget_get_height (picture));
  gtk_window_destroy (window);
  settle_window_layout ();
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
#ifdef __APPLE__
  if (g_getenv ("MESHMC_TEST_PRESENT_WINDOWS"))
    g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);
#endif
  display_available = gtk_init_check ();
  if (g_getenv ("MESHMC_TEST_REQUIRE_DISPLAY"))
    g_assert_true (display_available);
  if (display_available)
    {
#if defined(GDK_WINDOWING_X11) || defined(GDK_WINDOWING_WAYLAND)
      if (
#if defined(GDK_WINDOWING_X11)
          GDK_IS_X11_DISPLAY (gdk_display_get_default ()) ||
#endif
#if defined(GDK_WINDOWING_WAYLAND)
          GDK_IS_WAYLAND_DISPLAY (gdk_display_get_default ()) ||
#endif
          FALSE)
        g_log_set_writer_func (display_test_log_writer, NULL, NULL);
#endif
      adw_init ();
      mesh_gui_configure_text_focus (gdk_display_get_default ());
    }
  g_test_add_func ("/instance-ui/library-header-and-search", library_header_and_search);
  g_test_add_data_func ("/instance-ui/microsoft-verification-layout/wide", GINT_TO_POINTER (850), microsoft_verification_layout);
  g_test_add_data_func ("/instance-ui/microsoft-verification-layout/compact", GINT_TO_POINTER (400), microsoft_verification_layout);
  g_test_add_func ("/instance-ui/profile-account-menu", profile_account_menu);
  g_test_add_data_func ("/instance-ui/java-download-dialog/provider-unavailable", NULL, java_download_dialog);
  g_test_add_data_func ("/instance-ui/java-download-dialog/adoptium", GINT_TO_POINTER (JAVA_FIXTURE_ADOPTIUM), java_download_dialog);
  g_test_add_data_func ("/instance-ui/java-download-dialog/zulu", GINT_TO_POINTER (JAVA_FIXTURE_ZULU), java_download_dialog);
  g_test_add_data_func ("/instance-ui/java-download-dialog/semeru", GINT_TO_POINTER (JAVA_FIXTURE_SEMERU), java_download_dialog);
  g_test_add_data_func ("/instance-ui/java-download-dialog/mojang", GINT_TO_POINTER (JAVA_FIXTURE_MOJANG), java_download_dialog);
  g_test_add_data_func ("/instance-ui/java-download-dialog/mojang-empty", GINT_TO_POINTER (JAVA_FIXTURE_MOJANG_EMPTY), java_download_dialog);
  g_test_add_data_func ("/instance-ui/application-lifecycle", NULL, application_lifecycle);
  g_test_add_data_func ("/instance-ui/application-demo-without-account", GINT_TO_POINTER (TRUE), application_lifecycle);
#ifndef __APPLE__
  g_test_add_data_func ("/instance-ui/application-explicit-default-directory", GINT_TO_POINTER (2), application_lifecycle);
#endif
  g_test_add_func ("/instance-ui/adaptive-page-navigation", adaptive_page_navigation);
  g_test_add_func ("/instance-ui/adaptive-catalog-panes", adaptive_catalog_panes);
  g_test_add_func ("/instance-ui/preferences-compact-width", preferences_compact_width);
  g_test_add_func ("/instance-ui/adaptive-page-navigation-large-text", adaptive_page_navigation_large_text);
  g_test_add_func ("/instance-ui/version-and-log", version_and_log);
  g_test_add_func ("/instance-ui/instance-window-width", instance_window_width);
  g_test_add_func ("/instance-ui/icon-theme-collision", icon_theme_collision);
#ifdef MESH_MODPLATFORM_HTTP
  g_test_add_func ("/instance-ui/catalog-icons", catalog_icons);
  g_test_add_func ("/instance-ui/technic-catalog-install-selection", technic_catalog_install_selection);
  g_test_add_func ("/instance-ui/legacy-catalog-private-codes", legacy_catalog_private_codes);
  g_test_add_func ("/instance-ui/managed-pack-catalog-retry", managed_pack_catalog_retry);
#endif
  g_test_add_func ("/instance-ui/new-instance-and-icons", new_instance_and_icons);
  g_test_add_func ("/instance-ui/new-instance-compact-width", new_instance_compact_width);
  g_test_add_func ("/instance-ui/dialog-opening-selection", dialog_opening_selection);
  g_test_add_func ("/instance-ui/progress-dialog", progress_dialog_layout);
  g_test_add_func ("/instance-ui/pack-prompts", pack_prompts);
  g_test_add_func ("/instance-ui/curseforge-abort-during-resolution", curseforge_abort_during_resolution);
  g_test_add_func ("/instance-ui/world-action-dialogs", world_action_dialogs);
  g_test_add_func ("/instance-ui/servers-edit-and-reload", servers_edit_and_reload);
  g_test_add_func ("/instance-ui/shortcut-dialog-writes-script", shortcut_dialog_writes_script);
  g_test_add_func ("/instance-ui/export-dialog-saves-exclusions", export_dialog_saves_exclusions);
  g_test_add_data_func ("/instance-ui/pack-export-options/modrinth", GINT_TO_POINTER (TRUE), pack_export_options);
  g_test_add_data_func ("/instance-ui/pack-export-options/curseforge", NULL, pack_export_options);
  g_test_add_func ("/instance-ui/export-mod-list-preview", export_mod_list_preview);
  g_test_add_func ("/instance-ui/optional-mod-selection", optional_mod_selection);
  g_test_add_func ("/instance-ui/managed-pack-local-preflight", managed_pack_local_preflight);
  g_test_add_func ("/instance-ui/new-component-validation", new_component_validation);
  g_test_add_func ("/instance-ui/mods-filter-and-toggle", mods_filter_and_toggle);
  g_test_add_func ("/instance-ui/mods-page-loads-off-thread", mods_page_loads_off_thread);
  g_test_add_func ("/instance-ui/screenshot-file-actions", screenshot_file_actions);
  g_test_add_func ("/instance-ui/other-logs-read-and-delete", other_logs_read_and_delete);
  g_test_add_func ("/instance-ui/content-download-discard", content_download_discard);
  g_test_add_func ("/instance-ui/download-summary-ownership", download_summary_ownership);
  g_test_add_func ("/instance-ui/skin-render", skin_render);
  g_test_add_func ("/instance-ui/project-description-markdown", project_description_markdown);
  return g_test_run ();
}
